# Avatars: the character builder's base models

A character can be one of four base models from the character builder (charbuilder) instead of the built body:
**Woman, Thick woman, Young man, Buffed man**. New characters start as the Woman; the creator's Body tab picks any
of the four, or **Built** for the old built body (sliders, voxel hair). NPCs keep the built body for now.

## Where things are
- `src/character/Avatar.h`: the data (`gAvatars`, loaded from `data/avatars/` at startup), texture painting from a
  look (body, face, hair, clothes), `avatarFitModel` (the 15-bone body sized to a base) and `avatarSkin` (the base's
  23 bones from the body's 15, each frame).
- `src/render/CharacterRenderer.h`: `Character` uploads an avatar's meshes and textures (`uploadAvatar`); the colour
  pass and the edge pass draw them (`drawAvatar`, the `avBody` / `avNormals` programs).
- `src/character/Appearance.h`: `avatar` (-1 the built body) and the avatar's own choices (`avHair`, `avEyes`,
  `avBrows`, `avMouth`, `avLegs`, `avUnder`, `avJeans`, `avBottom`, `avWarmers`, `avShoes`, colour presets,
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
  they cover isn't drawn. **Shoes** keep their own textures; the feet are tucked a little inside them and the body
  stands on their soles.

## Updating the data
`tools/avatars/export_avatars.py <builder dir> data/avatars` with the builder served on :8766 (it reads what the
builder computes, the presets' painting and the hair bake, through `window.__export`); `tools/avatars/builder_consts.py
<builder dir>` first for the colour presets. The base models themselves are made in the builder project
(`tools/basemodels/` there).

## Not done yet
- Hair has no bones of its own (it follows the head); hair clipping is left for then.
- Worn gear (armour, the outfit pieces of the built body) isn't drawn on avatars; held items are.
- One level of detail; NPCs don't use avatars.
- Testing: the script commands `appearance <look_key>=<value>` and `charanim <category> <entry>` and `charturn <degrees>` (with `charscreen`).
