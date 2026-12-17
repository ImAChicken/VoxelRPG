# Avatars: the character builder's base models

A character can be one of four base models from the character builder (charbuilder) instead of the built body:
**Woman, Thick woman, Young man, Buffed man**. New characters start as the Woman; the creator's Body tab picks any
of the four, or **OG** for the original body (sliders, voxel hair). NPCs keep the built body for now.

## Using Style

In the pause menu choose Character and select a modern body. Open **Style → Looks** to try Ember, Solstice, Volt or Flint.
Use Apply to borrow just the hair, face or outfit. All loads the complete preset, including the base.
Undo and Redo remember up to 64 edits during the session. A slider drag counts as one edit.
Random respects the sections marked Keep under Looks. Reset style clears the extra layers and dyes.

- **Details** adds a resting expression, brow height, a nose, cheeks, a marking and eye details.
  Different gives the character's left iris its own colour. Natural restores the brows and mouth from Face.
  Blinks and speaking mouth shapes still play. Left and right always refer to the character.
- **Shape** adjusts eye tilt, iris size, brow width, mouth width and the pixel offset of the face marking.
- **Hair** on the main row selects the existing hairstyle. **Style → Hair** adds a dye region,
  individual locks, a fringe, a crown piece and a tail or twins. Left / dye colours the left lock and
  dyed region. Right colours the right lock and optionally the shine. Try short hair under a fringe.
- **Outfit** selects the garments. **Style → Gear** adds masks, collars, earrings, belts, back pieces,
  arm pieces, wrist and shin bands. Link sides copies left to right. Unlink to edit each side.
- **Dyes** overrides the existing preset on a worn top, shorts or skirt. Pick a pattern and edit Fabric
  and Trim. Right leg can override the legwear selected in Outfit. Choose Right leg in Channel
  to change its colour or Match left in the garment selector to link the two again. The same channels colour accessories. Metal controls hard accents. Copy a colour, switch
  channel and Paste to reuse it. Original restores each garment's own palette.
- **Favorites** saves the full character. The Load selector also lets you reuse individual sections from
  a saved modern look. Named sections of `saves/character_favorites.txt` can be shared between installs.
  Append a section under a unique name with the game closed to preserve your other favorites.
  Looks → Export writes the complete modern look to `saves/character_exchange.txt`, replacing that
  exchange file. Import reads the first modern preset in the file using the current Apply selection.

Pause the turntable to inspect an angle. Drag to rotate. Auto cycles through Body, Bust and Face framing.
The button below the preview cycles between Studio, Sunset, Moon and the current world light.
Settings → Graphics → Avatar light switches between Painted and Classic shading.

## Art direction and implementation

Keep the four base meshes, natural proportions and smooth body normals. Put hard edges on sculpted hair,
folds and accessories. Use pixel motifs at the existing texture density. Check the face close up and check
the silhouette at gameplay distance from the front, side and back on each base.

- `AvatarStyle.h` holds optional choices. `look_style` uses the order of `choices()`, with separate RGB
  lines. Append new fields and clamp reads. Missing fields default to zero. OG keeps its original ID -1.
  The game shares the same text format across players, favorites, networking and `data/avatars/looks.txt`.
- `Avatar.h` composites sprites into the 128 × 128 face, clips iris changes to the eye whites, and
  applies garment dyes to the existing colour keys. The renderer groups dyed hair triangles in the rest
  pose so the colour stays with moving locks. A border may follow the edges of a large triangle.
- `AvatarPieces.h` generates palette-indexed geometry at appearance upload. Joint positions come from
  the shaped skeleton. The final accessory draw reuses the matrix slots after the 23 body joints for
  secondary motion on side locks, tails and the split mantle. Rigid accessories can intersect other pieces,
  especially at extreme proportions or poses. These pieces are cosmetic and have no gameplay stats.
- `hair_test` checks serialization, all four bases, expression frames and the accessory vertices.
  From the repo root, run `python3 tools/avatars/preview.py > preview.txt` and start the client with
  `VOXELRPG_SCRIPT=preview.txt` in a scratch directory containing a copy of the game data and shaders.
  The script writes face, outfit and rear views for each preset and exits. On the Style tab the optional
  second number in `charscreen 7 <page>` selects the page, starting at zero.

## Where things are
- `src/character/Avatar.h`: the data (`gAvatars`, loaded from `data/avatars/` at startup), texture painting from a
  look (body, face, hair, clothes), `avatarFitModel` (the 15-bone body sized to a base) and `avatarSkin` (the base's
  23 bones from the body's 15, each frame).
- `src/render/CharacterRenderer.h`: `Character` uploads an avatar's meshes and textures (`uploadAvatar`); the colour
  pass and the edge pass draw them (`drawAvatar`, the `avBody` / `avNormals` programs).
- `src/character/Appearance.h`: `avatar` (-1 the built body) and the avatar's own choices (`avHair`, `avEyes`,
  `avBrows`, `avMouth`, `avLegs`, `avUnder`, `avJeans`, `avTop`, `avBottom`, `avWarmers`, `avShoes`, colour presets,
  `legColor`); saved as `look_avatar=` and `look_legc=` lines (looks from before avatars read as the built body).
  `Appearance::starter(n)` is a new character's look.
- `src/ui/CharacterScreen.h`: the avatar versions of the Body, Face, Hair and Outfit tabs.
- `data/avatars/`: `avatars.toml` (preset names and labels, colours, the face sprite layout, each base's face
  feature positions), per base `<id>/avatar.vav` (skeleton and meshes), `<id>/layer_*.png` (the painted presets as
  slot maps), `<id>/hair_*.png` (the baked hair's colour keys); shared `face_sprites.png`, `shoes_*.png`, `wear_*.png`.
  `CREDITS.md` there lists where the pieces come from.

## Proportions
The Body tab has Height and up to fourteen sliders (-1..1, 0 the base as made): Shoulders, Chest (the ribcage),
Bust (the two women only), Waist, Hips, Butt, Arms and Legs (thickness), Arm length, Leg length, Torso length, Neck
and Head. Shoulders, Hips, Arms and Head reuse the built body's `shoulders`, `hips`, `limbs` and `head` fields; the
rest are `avChest`, `avWaist`, `avThighs`, `avArmLen`, `avLegLen`, `avTorsoLen`, `avNeck`, `avButt` and `avBust`,
saved as `look_avshape=` (9 floats, in that order; a shorter line leaves the rest at 0). Skin colour sits at the top
of the Face tab.
- `avatarShape(base, look, S)` rebuilds the base's 23 rest joints with the lengths and widths changed, top-down,
  then sets the feet back on the ground and recomputes the height. The 15-bone body is sized to these joints, so
  animation, held items and the ground all follow.
- `avatarMove(base, S, p, bone, weight)` moves each vertex (body, hair, clothes and shoes alike, so clothes stay on):
  limb thickness pushes out from the bone, waist, hips and chest (ribcage) scale round the spine in bands, the bust swells round
  the base's chest front points and the butt round its backmost points (both found at load, `prepare`), the head scales round the Head joint, then the joint changes are carried along each bone.

## How an avatar moves
The 15-bone body (`CharacterModel`) still does everything: the animator and clip retargeting, the ragdoll, held
items, the feet on the ground, the hit capsule. For an avatar it's sized to the base's own joints, arms and legs
straight down (the animator's rest), scaled to the look's height. Each frame the base's bones follow it: arms,
legs, head and pelvis take their body bone's turn, lined up from the base's A-pose; the three spine bones and the
neck share the turn between pelvis, chest and head; the collarbones follow the chest. So whatever drives the body
(a clip, a procedural move, the ragdoll) drives the avatar.

## What's painted, and how
- **Body** (256 × 256, the builder's paper-doll layout): the skin, then legwear, underwear and jeans, each a preset's
  slot map coloured from the look (legwear: `legColor`, underwear: top colour, jeans: bottom colour).
- **Face** (128 × 128): the builder's pixel sprites (eyes with the iris as its own layer, brows, mouth), stamped at
  the base's feature positions; blinking and two talking mouths are their own textures.
- **Hair**: 30 styles. 19 are in `avatar.vav`; the other 11 (the SirLancelot VRoid pack, ids `VR*`) are in each
  base's `hair_extra.vav` (with their `hair_VR*.png` keys), read when it's there. The Hair tab lists the styles the
  base has (`AvatarLibrary::hairChoices`, Bald last), and a look naming a missing one shows just the scalp cap. The new ids come
  after Bald in `avatars.toml`, so saved looks keep their hairstyle. New male characters start in Short parted
  (Young man) or Side-swept short (Buffed man) when they're there (`starterHair`), else Messy short.
  The builder's pixel bake (each hairstyle's charts and keys), in the hair colour (base, shade, shine,
  deep). Drawn lit only by the sky and lamps: its light is in the bake.
- **Clothes** (shorts, pleated skirt, leg warmers): colour-key textures in one of their colour presets; the skin
  they cover isn't drawn.
- **Tops** (T-shirt, Striped tee, Flannel): wear meshes made per base by `tools/avatars/add_shirts.py`, see below.
  The body's hide bits 2, 3, 4 mark the skin under each (and the shorts' and skirt's points under it, so their
  waistband stays inside); `avlook::TOP_HIDE`. **Shoes** keep their own textures; the feet are tucked a little inside them and the body
  stands on their soles.

## Tops: how they're made
`tools/avatars/drape.py` builds a shirt from a base's own body, so every top fits every base:
- a distance field round the torso that **hangs**: going down, a point is at most a little (`taper`) further from
  the cloth than the point above it, so the cloth falls from the bust, chest and shoulder blades instead of following
  the skin back in (only the ribcage, belly and bust hang: hanging from the shoulders made webs beside the arms);
- a field round each upper arm (and forearm for long sleeves) that flares toward the opening, blended at the shoulder;
- the surface a few mm out (`gap`), cut at the hem (from the pelvis joint; `tail` dips it front and back), the
  neckline and the sleeve end (`sleeve`: 1 at the elbow, 2 at the wrist).
`add_shirts.py` smooths it, adds folds where it hangs off the skin, reduces it to ~5,000 triangles, adds the flannel's
collar, takes weights from the skin near each point and smooths them over the shirt (the front below the bust moves
as one panel), lays out its texture (torso round the body, seam at the back; the sleeves; the collar), paints the
pattern in metres (same size on every base) as colour keys, and marks what it covers. The settings per top are at
the top of `add_shirts.py` (`SHIRTS`, `PRESETS`). A new top: add an entry there and to `avlook::TOPS`.

## Hair that swings
Every hairstyle on every base has bones down the hair that hangs free (`data/avatars/<id>/hair_bones.bin`, made by
`tools/avatars/hair_bones.py`); without the file the hair just follows the head, as before.
- **The rig** (`hair_bones.py`): hair below the ears, or standing well off the skull (ponytails, twin tails), is
  free; the scalp, crown and fringe stay on the head. The free hair is cut into 12 slices round the head; a slice that
  hangs at least 8 cm gets a chain of 3–5 points down the middle of its hair; neighbouring chains that run close
  together are made one (a ponytail down the middle of the back); chains in neighbouring slices are **linked**. Each
  point of the hair is weighted along its chain and to the chains of the slices either side (no seams); hair hugging
  the scalp at the top of a chain stays on the head. At most 40 bones a hairstyle. Also per base: spheres for the
  skull, neck, chest, upper back and shoulders.
- **The swing** (`src/character/HairSim.h`, no GL): each chain's points fall with gravity, keep moving (damped)
  when the head moves, are pulled back toward the hairstyle's shape (more at the root), keep their lengths, don't
  bend more than 40° from the hairstyle's shape at a joint (more folds the mesh), keep their distance from the linked
  chains (the hair moves as a sheet), and stay out of the spheres. Steps at 60 a second; a teleport puts it back in
  shape. The settings are at the top of the class.
- **Drawing** (`render/CharacterRenderer.h`): the hair's points use skin matrices after the 23 joints (`AV_SKIN` = 64,
  `uSkin[64]` in the avatar shader). `Character::animate` banks the frame's time; the first draw after it steps the
  hair (it needs the world pose), and the other draws that frame (normals, edges, a portal's copy) use the same
  bones, kept relative to the head. The spheres and the chains' rest points are moved with the body's proportions.
- `tests/hair_test.cpp`: the swing (keeps shape, lags and settles, lengths, spheres, links, teleport) and every
  base's hair bones (every hairstyle rigged, weights sane).

## Updating the data
`tools/avatars/export_avatars.py <builder dir> data/avatars` with the builder served on :8766 (it reads what the
builder computes, the presets' painting and the hair bake, through `window.__export`); `tools/avatars/builder_consts.py
<builder dir>` first for the colour presets. The base models themselves are made in the builder project
(`tools/basemodels/` there). Then `tools/avatars/add_shirts.py data/avatars` puts the tops back in (the export
rewrites avatar.vav and avatars.toml without them); it needs numpy, scipy, scikit-image, Pillow and `bpy`. And
`tools/avatars/hair_bones.py data/avatars` (numpy only, a few seconds) whenever the hair meshes change: the game
leaves out a hairstyle's bones if its point count no longer matches.

## Not done yet
- Hair: the chains only keep their points out of the body spheres; the hair between points can still cut a
  shoulder in big swings. Bangs and the crown don't move. No wind.
- The tops' rough edges (ROADMAP "Avatars"): the hem doesn't ride up with raised arms, loose hems don't swing.
- Worn gear (armour, the outfit pieces of the built body) isn't drawn on avatars; held items are.
- One level of detail; NPCs don't use avatars.
- Testing: the script commands `appearance <look_key>=<value>` and `charanim <category> <entry>` and `charturn <degrees>` (with `charscreen`).
