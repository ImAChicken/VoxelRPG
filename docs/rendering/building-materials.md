# Building materials

The hammer's detailed materials (Grey Ashlar, Red Brick, Wood Shingles and the rest) are drawn at a much finer grain
than the 16 pixel block tiles. There are no picture files behind them. The game draws a **pattern** when it starts and
puts **colours** on it.

![Bricks and rubble with Surface depth on High](images/building-materials.jpg)

## A pattern has no colour

Eddie, 2026-12-23: "we want greyscale or rgb so we can assign color and reuse textures". So a pattern is a mask, and
each channel answers a different question (`src/render/BuildingPatterns.h`):

| Channel | What it says |
|---|---|
| Red | light and shade, with 184 meaning "the material's colour as it is" |
| Green | how much of this spot is the joint: mortar, or the gap between two boards |
| Blue | which stone, brick or shingle this is: one number for the whole piece |
| Alpha | how high it stands, for Surface depth |

Every pattern covers 4 feet (12 voxels) and repeats without a seam.

| Pattern | What it is |
|---|---|
| `brick` | ten rows of brick |
| `ashlar` | cut stone in rows of different heights |
| `blocks` | big, even cut stone |
| `rubble`, `fieldstone`, `cobbles` | stones packed at random: chunky, flat, round |
| `setts` | square pavers |
| `herringbone` | short boards laid on the slant |
| `shingles` | split wood, each hanging a different length |
| `limewash`, `boards`, `pantiles`, `reed`, `paving` | the first five, from `CoastalPatterns.h`: one colour, no joint, and their heights read from their brightness |

## Colours are data

`data/registry/detailed.toml` names a pattern for each block and up to three colours:

```toml
[[detailed]]
block = "red_brick"
pattern = "brick"
color = [0.50, 0.25, 0.18]    # its own colour (left out: the block's, in blocks.toml)
joint = [0.84, 0.78, 0.70]    # the mortar
accent = [0.58, 0.36, 0.24]   # what some of the bricks are more like than others
```

The red, brown, dark and cream bricks are all this one pattern. Press **F7** in game to see a changed colour.

A new material is a block in `blocks.toml`, an entry here, and the material's name in the `materials` sets of
`structures.toml` so the hammer offers it.

## Surface depth

Settings > Display > Surface depth walks each pixel's line of sight into the wall, so mortar sinks and stones stand out
(`shaders/chunk.frag`). It reads the alpha channel. A stone's painted light doesn't come into it, so a dark brick is no
deeper than a light one. `depth` in `detailed.toml` scales it for each material. It moves what's drawn on a face, not the
face's outline: a wall's corner is still straight.

Settings > Building textures > Plain draws each block with the ordinary tile of the block named in `like`.

## Looking at them

```
DETAIL_SHEET=sheet.ppm build/bin/flat_test
```

draws every material with its heights beside it. `flat_test` also checks that each one repeats without a seam and that
its joints are lower than its stones.

## A new pattern

Add a branch to `buildpattern::mask` and its name to `NAMES`. Work out each point as a `Piece`: how far it is from the
joint, where on the piece it lies, and the piece's number. `coursed`, `packed` and `herringbone` are the three layouts so
far. Anything taken from a position must be taken from it wrapped, or the pattern shows a seam every 4 feet.
