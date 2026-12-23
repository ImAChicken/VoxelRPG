# Avatars: the character builder's base models

A character can be one of four base models from the character builder (charbuilder) instead of the built body:
**Woman, Thick woman, Young man, Buffed man**. New characters start as the Woman; the creator's Body tab picks any
of the four, or **OG** for the original body (sliders, voxel hair). NPCs keep the built body for now.

## Design and Presets

The Body waist slider extends to 3.5 for fuller builds. Its midpoint stays at zero, and values through 1 retain their previous shapes.

In the pause menu choose Character and select a modern body. Open **Presets → Built-in** to try Ember, Solstice, Volt or Flint.
Use Load to borrow just the hair, face or outfit. All loads the complete preset, including the base.
Undo and Redo remember up to 64 edits during the session. A slider drag counts as one edit.
Random respects the sections marked Keep under Design > Tools. Reset style clears the extra layers and dyes.

- **Details** adds a resting expression, brow height, a nose, cheeks, a marking and eye details.
  Different gives the character's left iris its own colour. Natural restores the brows and mouth from Face.
  Blinks and speaking mouth shapes still play. Left and right always refer to the character.
- **Body > Belly depth** adjusts the front of the abdomen independently of
  waist width. The five positions use the torso weights in avatarMove so
  fitted layers and garments sampled from the body follow the same profile.
- **Awareness and defense**. A local player avatar reacts when a living NPC
  targets it and sees it. All observers share a three-second all-clear period.
  Noise alone does not trigger it. The startle lasts 260 ms, then focus
  lasts 500 ms. Aiming, attacking and injury take precedence. The effect
  depends on the local NPC target and sight data being available.
  A successful parry goes from focus to a brief smirk. A perfect dodge or
  clean block braces the face. A broken guard looks worried after the
  initial damage reaction if time remains. These transient expressions
  use the resolved SimEvent and leave damage flashes and outlines alone.
  In Face > Expressions, test an event to return to the selected pose
  afterwards. Script charface 4 0 N with N=1 hit, 2 spotted, 3 parry,
  4 dodge, 5 guard break, 6 block, 7 landing, 8 low health, 9 recovery.
  The previews do not apply damage or stun.
- **Grit and Relief**. A fast fall followed by ground contact within 180 ms
  produces Grit then Focus. Flying cancels the landing. A hit at or below
  20% health flinches, clenches, then holds Worried until at least 35%.
  Healing across that threshold gives 650 ms of Relief. Speech, combat
  and injury override these quieter cues. Only actual damage flashes white.
  The low health preview shows the onset and returns to the selected face.
  Use charface 4 10 or charface 4 11 for the new held expressions.
- **Combat and environment**. Player and humanoid NPC models flash white
  on nonlethal health loss. The mix peaks at 62% for 40 ms, then fades
  by 150 ms before fog. Held items keep their color. The status outlines
  remain independent. Each rendered body tracks its own health, ignoring
  initial spawn, revival and maximum-health clamps. Changes between frames
  are sampled as a net loss. Other monsters retain their existing flashes.
  Avatar priorities are flinch (190 ms or hitstun), freeze (tired), fast
  fall (surprised below -38 voxels/s), guarding or aiming (focus), attack
  (angry), speech, burn (worried), and poison or fatigue (tired).
  Fatigue starts below 16% stamina and releases at 30%. No save fields.
  Test hit previews the flash and flinch. Script charface 4 0 1 to trigger
  it, or charface 4 N with N=7/8/9 for Flinch, Focus or Tired.
- **Face > Expressions** previews eleven expressions. Auto follows the current
  voice. Select a pose to hold it on this page while using Speak. The three
  example buttons switch to Auto and play a line without editing the Voice
  tab text. Resting face shares Design > Details > Mood and is saved.
  Preview choices are temporary. Use charscreen 1 and charface 4 N to
  inspect Auto (0), Happy, Angry, Worried, Surprised, Smug or Skeptical (6).
- The voice planner assigns one reaction per sentence using English words
  and punctuation. For example, Hello! Are you sure? smiles then raises
  one brow. Unmarked statements use the saved mood. This is a short list
  of cues and has no context or negation handling. AudioEngine::faceOf
  samples mouth and reaction at the same playback time. Pauses retain the
  cue until the next sentence or playback ends. The avatar texture cache
  includes the cue for every blink and mouth slot. OG characters keep their
  existing mouth animation. No new save fields.
- **Face > Grooming** offers brow angle and weight, facial hair styles,
  and a shared beard and mustache color. Choose Custom to adjust hue, saturation and lightness or
  Match hair to follow the hairstyle. Salt & pepper keeps its gray locks.
  Sculpted beards from Goatee through Bushy have four lengths. The lower
  locks extend below the mouth while the roots stay in place.
  Loading Face includes grooming. Loading a full preset includes belly depth.
- **Design > Shape** offers independent mustaches, beards and glasses.
  Choose a shape and then a finish separately for the mustache and beard.
  Painted keeps the original pixel art. Sculpted builds a head-bound mesh
  in the selected facial hair color. Salt & pepper adds lighter locks to the sculpted beard.
  Both kinds can be mixed. Masks hide sculpted facial hair until removed.
  AvatarPieces::facialHair samples the base face at the roots and builds
  overlapping sections around a clear opening for the talking sprites.
  Round, Square and Browline are 3D head accessories. Their rims, bridges
  and temples follow head scale and eye height. The lens openings are clear.
  Preset thumbnails show the face texture only. Select a look to see its 3D accessories.
  The two finish fields follow glasses in look_style. Missing fields default
  to painted, preserving older characters. Load Face copies both finishes.
- **Design > Layers > Lower > Sweatpants** uses Fabric color and the cloth
  profile for lower 5. A lowered elastic band gathers at the hips with two drawcords. The cuffs stay fitted while two cloth drivers move
  the folds above the ankles. Sweats cover legwarmers and boot tops.
  The suit takes precedence when enabled.
- **Presets > Built-in** includes editable Asmongold, Hasan and Jack Black examples made from
  the supplied photos. Use Load All for their complete outfits and bases.
- **Conversation and idle motion**. Face > Expressions > Preview listening
  sweeps an imaginary speaker across the preview. Try Speak at the same
  time. Script charscreen 1, charface 4 0 and charlisten 1 on separate
  lines. Use charlisten 0 to stop. No changes to saved faces.
  During a conversation, avatar participants use eye height and bearing.
  Eye motion leads a turn of up to 29 degrees. Attention releases between
  65 and 100 degrees off axis. Quiet idle glances alternate sides. Low
  stamina increases breathing. A phrase after 300 ms of silence can nod
  once per 750 ms, with a small elbow accent when unarmed. Active attacks,
  defensive poses and authored clips suppress the additive gestures.
- **Facial motion** follows camera direction in the creator and local view.
  A speaking avatar within eight world units glances toward the player when
  in front. FaceMotion.h smooths yaw and pitch to two horizontal pixels and
  one vertical pixel. Speech raises the existing brows up to two pixels,
  easing down between phrases. Each of the six cached face slots refreshes
  only when drawn with different offsets. No extra save or network fields.
- **Face > Proportions** adjusts jaw width, chin shape, cheek fullness,
  nose size and eye spacing. Each has five steps. Reset proportions restores
  just these five fields. Face > Colours holds skin, iris and lash colors.
  Load Face copies the proportions along with the selected sprites.
  The five look_style fields following the finishes range from -2 to 2 in the order above.
  Then come belly depth (-2..2), brow angle (0..4), brow weight (0..2),
  beard length (0..3), custom color flag (0..1) and three RGB bytes.
  Missing fields default to zero. AvatarShape::sculpt also fits facial hair,
  masks and glasses. Eye spacing moves the eye sockets' sprites and brows.
- **Face > Features > Iris** keeps the selected lids and lashes. Original uses the eye's
  own artwork. Eight alternatives reuse iris pixels from the eye sheet before
  tilt, size and pupil adjustments. The irisDesign field selects the iris
  and defaults to zero for older saves. Closed lids hide it.
- **Face > Features > Mouth** adds Fang, Wry, Tiny, Uneasy, Grin and Doll after the ten
  atlas mouths. Natural uses the chosen mouth. Other moods use their expression's
  mouth. Each has rest, soft and wide poses in AvatarFace.h using the atlas palette.
  The Voice preview and game use the existing mumble amplitude thresholds of
  0.18 and 0.55. The renderer caches each pose with eyes open and blinking.
- **Shape** adjusts eye tilt, iris size, brow width, mouth width and the pixel offset of the face marking.
- **Hair** offers Library, Kite bob, Tide sweep, Reed fall, Original and nine additional cuts. Waves has four moving sections that fall to the shoulders. High part sweeps the temples back above long locks. Curls layers short curved locks over a tapered cap. Library uses sculpted profiles. Original shows the imported mesh and rig at the same saved index. Both accept the existing fringe and extensions. The first three shaped cuts have their own bangs and back sections.
  Kite bob has a short flipped outline, Tide sweep has a side part and Reed fall
  has a blunt fringe and long shoulder locks. Try Ember, Solstice and Volt in Presets.
  The shaped cuts replace the library mesh while selected. The Side locks selector controls
  the colour placement on the face-framing sections. Short also shortens them.
  Hair colour, dye placement and Highlights remain editable. **Design → Hair** adds a dye region,
  individual locks, a fringe, a crown piece and a tail or twins. Left / dye colours the left lock and
  dyed region. Right colours the right lock and optionally the shine. Try short hair under a fringe.
- **Outfit** selects the garments. **Design → Gear** adds masks, collars, earrings, belts, back pieces,
  arm pieces, wrist and shin bands. Link sides copies left to right. Unlink to edit each side.
- **Design → Suit** outfits any modern base in a dress shirt and trousers.
  Switch Suit on and set Jacket to Buttoned, Open or None. Tie works in all
  three states. Colour selects Jacket, Trousers, Shirt or Tie. Choose a swatch
  or adjust Hue, Sat. and Light. Copy and Paste match two pieces.
  The buckle uses Metal. Shoes stay selected. Turn Suit off to restore the
  previous clothing and covered gear. The suit is cosmetic.
- **Layers** includes four garments extracted from the supplied models.
  Select Sailor crop or Harbor shirt under Outerwear, then Sailor skirt or
  Trail shorts under Lower. Mix them freely. Both tops include sleeves and
  temporarily cover the Arms layer. Sailor crop also covers the Outfit shirt.
  Harbor shirt stays open over it. Both bottoms cover the Outfit bottom.
  With Harbor shirt and Trail shorts together the shirt sits outside the
  waistband. The shorts use a darker shade of Fabric with unchanged trim
  and hardware. The pairing needs no extra save fields.
  Set a layer back to None to restore the underlying selection.
  Other Outerwear options include an open cropped jacket, a sun plate and a bomber. Arms adds a left sleeve, paired pauldrons or puff sleeves.
  Lower adds a pleated overskirt or cargo shorts. Boot tops adds laced cuffs or greaves
  above your selected shoes. Boot tops hide the Trim shin bands until you select None.
  Fabric, Trim and Metal share the Dyes palette. To borrow these pieces without
  changing your face or body, choose Presets, set Load to Outfit and select a preset.
  Try Ember for the asymmetric jacket, Solstice for plate, Volt for the bomber and
  Flint for a mixed set. Set individual layers to None to see the underlying outfit.
  These pieces have no stats. The overskirt responds to thigh movement. High kicks can
  still pass through its limited range of motion. Long shirts can show below cropped jackets.
- **Dyes** overrides the existing preset on a worn top, shorts or skirt. Pick a pattern and edit Fabric
  and Trim. Right leg can override the legwear selected in Outfit. Choose Right leg in Channel
  to change its colour or Match left in the garment selector to link the two again. The same channels colour accessories. Metal controls hard accents. Copy a colour, switch
  channel and Paste to reuse it. Original restores each garment's own palette.
- **Presets** saves the full character. Type a name and choose Save or press Enter.
  Saving the same name updates that personal preset. My presets includes earlier favorites.
  Built-in looks remain unchanged. The Load selector also lets you reuse individual sections from
  a saved modern look. Named sections of `saves/character_favorites.txt` can be shared between installs.
  Append a section under a unique name with the game closed to preserve your other favorites.
  Design → Tools → Export writes the complete modern look to `saves/character_exchange.txt`, replacing that
  exchange file. Import reads the first modern preset in the file using the current Load selection.

Select Left, -45, Front, +45, Right or Back below the preview to hold that angle across tabs.
Drag for a custom angle. Spin resumes rotation and Center restores automatic face framing.
Auto cycles through Body, Bust and Face framing. Speak plays the Voice tab's test line
with the current voice while you edit. Preview controls do not change saved presets.
The button below the preview cycles between Studio, Sunset, Moon and the current world light.
Settings → Graphics → Avatar light switches between Painted and Classic shading.

## Sculpted hair library

Choose **Hair > Cut > Library** and pick a tile. Each of the 29 named styles
uses the same index as before. Bald still shows the scalp cap. Select Original
to compare the same tile with the imported version. The choice travels with
a favorite, an exported look or the Hair section of a saved look. Older looks
open with Library. The three standalone cuts use their own geometry.

The keys in `data/registry/haircuts.toml` match the mesh IDs from
`data/avatars/avatars.toml`. Keep those IDs stable. Adjust the fringe, back,
length, side length, wave, spread and crown lift there, then press F6 in game.
Distances are in face widths. Invalid profiles reject the reload. A missing
profile leaves that tile on its original mesh. Adding a completely new tile
also requires a catalog entry and a mesh on each supported base.

At upload, AvatarPieces builds a scalp shell, fringe panels and tapered locks
for the shaped head. Separate guides drive rear sections, side locks, tied
tails and plaits. Two-tone buns use the accent dye. A manual fringe replaces
the profile bangs. Manual side locks and extensions use the accessory pass.
The generated hair uses its own chains with limited bend. Original uses the
imported mesh, baked weights and collision spheres. Long Library hair can
pass through shoulders or a mantle, especially on a sharp turn.

Run `hair_test` from the project root after editing the profiles. Inspect
the eyes, temple outline and tied sections from both sides and in Moves.

## Clothing materials

### Suit

The three suit fields in look_style are suit (0 off, 1 on), jacket (0 buttoned,
1 open, 2 none) and noTie (0 tie, 1 bare collar). Missing values default to
zero. Four RGB keys store the colours independently, look_avcoat,
look_avtrousers, look_avshirt and look_avtie. Applying Outfit also copies them.
AvatarPieces::layers fits the suit to the shaped body. The jacket fronts use
the suit/1 canvas profile in clothing.toml. An exposed tie uses suit/2 cloth.
A buttoned jacket holds the tie against the shirt. The sleeves and trousers
follow the arm and leg joints. The sleeves use two forearm cross sections
to centre the taper and oval cuffs. The raised collar uses neck length and
local mesh bounds, including vertices weighted to the clavicles or head.
Check cuffs, shoulders and shoes during extreme poses.

### Imported garments

Outerwear 4 and Lower 3 use the clothing primitive in ryuko/source/Ryuuko_post6.glb.
Outerwear 5 and Lower 4 use the tops and bottoms groups in free6/source/untitled.obj,
excluding a detached wristband. To regenerate from charbuilder_source_models.zip,
run `python tools/avatars/extract_outfit.py PATH_TO_ZIP src/character/OutfitMesh.h`
using Python 3, NumPy and Pillow. Rebuild after generation. The header contains
actual garment geometry, UVs and dye masks derived from the source textures.
Source bodies, original skeletons and full textures are excluded. Commercial
distribution rights for these assets have not been verified.

AvatarPieces::layers maps each garment to the current body and remaps sleeve
and leg influences to the local joints. Cloth drivers move cuffs and the skirt
hem. Fabric, Trim and Metal colour the UV masks. Gear uses the first atlas row.
Check high strides and shoulders on all bases. Cloth layers can still intersect.

### Material profiles

Each garment in `data/registry/clothing.toml` uses its saved slot and option ID.
Keep these numbers stable. A piece's `material` selects a shared profile. Cloth is
loose, canvas holds its shape, leather moves a little and metal stays rigid.
Changing a dye only changes the colour. The Metal swatch can paint a buckle on
a cloth garment without changing the movement of the surrounding cloth.

Press **F6** in game after editing the table. A successful load refreshes the
material settings the next time the renderer builds the look. A rejected table
leaves the last successful load intact. Keep slot and ID pairs unique.
Set `travel` to zero to make a layer rigid. For flexible hems it limits movement
in metres. Raise `spring` to restore the original shape faster. Smaller `damping`
retains less velocity. `gravity` pulls free edges down in metres per second squared.

The renderer advances clothing once per animation frame, in 60 Hz steps.
The pleated skirt has a closed ring of 12 connected points. Open jackets have
a break at the front. The upper seams follow the skeleton. Sleeve ends, cargo
shorts and soft boot tops use shorter travel. The split mantle still uses the
two linked hair chains, with material travel mapped to a bend limit.
Bolero and puff sleeves use a continuous mesh with a gradual elbow bend.
Long sleeves hide Trim wrist and arm pieces on that side without clearing the selection.
Cargo shorts share a waistband and a centre seam between the legs.
The cuff is pinned at the wrist, with a loose fold above it. The skirt transfers
some weight from pelvis to thigh toward the hem. The centre stays more mobile
so the pleats can bridge a stride. The cropped jacket and bomber use the torso outline from the supplied
charbuilder pack. The bolero and puff sleeves use its upper sleeve sections.
Box pleats use its skirt outline. These are rebuilt on the four modern bodies
using the current skeleton, fitted body envelope and existing material drivers.
The original triangles, textures and rig are not loaded by the game.

To regenerate the measurements with Python 3 and NumPy from the repo root, run
`python tools/avatars/bake_garments.py PATH_TO_ZIP src/character/GarmentFit.h`
with charbuilder_source_models.zip. The tool intersects the clothing triangles
in ryuko/source/Ryuuko_post6.glb with horizontal planes and transverse arm
planes. The header stores radii and offsets in millimetres. Rebuild after edits.
F6 reloads material settings only for these pieces. The archive contained no
license file for this model that we could confirm. Review provenance before
commercial distribution. Keep source assets outside the repository.

Only the skirt checks thigh contact. There is no general cloth collision
between layers. The original shirt meshes and OG body use their existing rig.

To inspect motion, load Ember or Volt in Presets, then open Moves and try walking
and turning. Compare Solstice's rigid plate with her moving mantle. Run
`hair_test` from the repository root for motion and skinning checks.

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
- The cut field of `look_style` selects Library (0), Kite bob (1), Tide sweep (2)
  Reed fall (3), Original (4), Crew fade (5), Rough crop (6), Side part (7), Quiff (8), Hawk (9), Curtains (10), High part (11), Curls (12) and Waves (13). Old saves default to Library. Short styles fit all four bases. In AvatarPieces::haircut, each short cut specifies six fringe heights and sweeps, temple and nape lengths, flare and crown lift. The ridged panels and broken highlights stay attached to the head. The first three shaped cuts use the scalp
  width, top and depth measured relative to the eyes. Each has two rear and two
  front chains, sharing eight skin matrices. The crown and fringe follow the head.
  Check the profile and rear view when pairing long hair with a mantle.
- `AvatarPieces.h` generates palette-indexed geometry at appearance upload. Joint positions come from
  the shaped skeleton. The final accessory draw reuses the matrix slots after the 23 body joints for
  secondary motion on side locks, tails and the split mantle. Rigid accessories can intersect other pieces,
  especially at extreme proportions or poses. These pieces are cosmetic and have no gameplay stats.
- `hair_test` checks serialization, all four bases, expression frames and the accessory vertices.
  From the repo root, run `python3 tools/avatars/preview.py > preview.txt` and start the client with
  `VOXELRPG_SCRIPT=preview.txt` in a scratch directory containing a copy of the game data and shaders.
  The script writes face, outfit and rear views for each preset and exits. Use `charscreen 4` for Presets. On the Design tab the optional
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

## Gear preview

Open Gear on an avatar. Use the arrows for Head, Torso, Hands, Legs,
Feet and Back. Each list comes from items.toml via the item's worn slot
and gear shape. Choose None to clear a slot or Remove all gear to reset.
Wind is shared with Hair. Switch to Moves to check a pose, or zoom to
Face to check the helmet. Preview gear stays on across tabs in this
session. It does not grant items, equip inventory or change saved looks.
Design > Trim holds the cosmetic accessories.

For a repeatable check, use charscreen 8, then chargear plate_cuirass
iron_gauntlets travel_pack. Check the wrist taper and centre ridge,
then add iron_helmet and check eye clearance on each base.

## Equipment clearance

Fitted avatar armour follows the ribs, belt and brow. The original
body keeps its own geometry. HairFit limits the change in rear depth
between rows without shrinking measured contacts. Overlapping spheres
guide moving chains over the back before the shader resolves strand edges.
This is a conservative envelope. Sparse strands can still kink on abrupt turns.

HairFit samples rigid torso triangle edges at each crossed height when
gear changes. Each upper arm uses the larger of its clothing radius and
its own fitted shoulder gear radius. These bounds follow posed joints in
the hair simulation and vertex shader. A wide plate can also increase
clearance farther down that arm. Check long hair in profile with a pack,
then unequip it and check that the hair settles back against the shirt.

## Wardrobe fit and creator presets

Hair has Style, Hairline and Colours pages. Height moves the front edge,
recession lifts the temples. Roots, tips and highlights have separate
overrides. The extra 14 trailing look_style values default to neutral
when loading old saves. Use charhair <page> <channel> in preview scripts.

The tee, striped tee and flannel use the clothing registry's shirtHem
points. The avatar vertex shader adjusts cloth for arm lift, elbow bend
and crouch in the colour and outline passes. These are approximate pose
corrections and loose edge motion, without full cloth collision.

Equipped items use the existing gear shapes and colours fitted to the
avatar skeleton. A temporary appearance hides conflicting cosmetics,
including hair under helmets and wings under packs. Unequipping restores
the saved selections. After charscreen, try chargear iron_helmet
plate_cuirass iron_gauntlets on one line. Empty chargear clears preview gear.

NPC look presets can specify creator with an exact shipped name from
data/avatars/looks.txt. See dusk_guard in data/characters/presets.toml
and data/registry/npcs.toml. Missing names fall back to normal preset
handling. Keep shared names stable. Private player saves are independent.

A look that starts from a creator preset can change parts of it, the same for all or by chance per NPC (`<part>_choices`): any `look_…`
line, and some that stand for one thing: `look_height` (16, 17, 18), `look_frame` (thickness: shoulders, ribs, waist, hips, arms, legs, belly)
and `look_back` (0 nothing, 4 a quiver); for the head `look_haircut` (hair, cut), `look_features` (eyes, brows, mouth, nose), `look_jaw`,
`look_beard` and `look_marks`. The bandits do: all wear Archer in 3 heights, 3 builds, 12 greens, oranges and browns and 18 haircuts, and only
`bandit_archer` has the quiver.

## Wind and garment clearance

- Hair > Preview wind offers Still, Breeze and Gusts. The preview setting
  carries to other tabs, including Moves, and does not change a saved look.
  Test with charscreen 2 and charwind 0, 1 or 2. In play, Wind.h supplies
  direction and strength. Local skylight and canopy reduce the effect.
  Relative air uses movement velocity in metres per second. Existing fixed
  steps handle jump inertia, sudden stops and settling. Long frames reset.
- In data/registry/clothing.toml, drag (0..2, default 1) scales the wind
  and movement force on cloth drivers and the split mantle. Zero travel
  remains rigid. F6 reloads the table. Original tops without drivers stay
  fitted to the body.
- Generated forehead tips blend into one short head-relative guide when
  a matrix slot is available. Roots and crown stay fixed. Both library
  and accessory chains test segments against posed upper-arm spheres.
- HairFit samples the shaped body and worn layers at upload. Ten horizontal
  sections store eight directions of clearance, plus fitted sleeve radii.
  The shared color and outline vertex shader pushes strand vertices clear of
  the posed torso, collars and upper arms. The sections follow the spine
  and moving mantle guides. The upload copy reuses the consumed hide byte
  as a strand mask. Files and the 64-matrix skin budget are unchanged.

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
- Hair clearance approximates surfaces. Check large triangles, fast crossed-arm
  poses, loose hems and extreme head turns. No strand self-collision or
  collision against other characters or scenery.
- Check flannel collar and length, armour seams and extreme proportions.
- One level of detail. Profile before deploying avatar crowds.
- Testing: the script commands `appearance <look_key>=<value>` and `charanim <category> <entry>` and `charturn <degrees>` (with `charscreen`).

## Caribbean creator samples

Presets reads public looks from data/avatars/looks.txt. The NPC appearance registry in data/characters/presets.toml references each display name exactly. Change both together when renaming. Personal favorites are separate.

| Creator | NPC look | Outfit |
| --- | --- | --- |
| Archer | coast_archer | Ranger sweep, long pointed ears, blue tunic, leather gloves, folded boot tops and quiver |
| Maris - reef guide | coast_reef_guide | Turquoise sailor crop, coral trim, trail shorts |
| Teo - dockwright | coast_dockwright | Rust shirt, brown work apron, gloves, cargo shorts and laced boots |
| Inez - innkeeper | coast_innkeeper | Gold harbor shirt, plum sailor skirt and teal tights |
| Nia - merchant | coast_merchant | Mango harbor shirt, earrings and cargo shorts over teal leggings |
| Rosa - cafe cook | coast_cook | Tomato shirt, cream apron with mint trim and sneakers |
| Dante - bartender | coast_bartender | Turquoise shirt, midnight apron with gold trim and boots |
| Luna - bookseller | coast_bookseller | Indigo tunic, lilac edging, split mantle and glasses |

These are appearance choices only. A village may use the look IDs independently of equipment, schedules and housing. No residents spawn from a look record alone. Run hair_test for creator round trips and npc_test for registry resolution.

### Imported wardrobe

Open Presets to try the four looks. Outerwear and Lower can be changed independently. Disable Suit to see those layers. Head coverings suppress Amethyst. The presets do not add villagers or alter shop assignments.

| Preset | Outerwear | Lower | Source |
|---|---|---|---|
| Aki | Maple kimono (9) | Maple dress (7) | Elven Couple with Annie's Amethyst cut (15) and tintable Amber iris (9) |
| Ren | Indigo haori (10) | Indigo pants (8) | Elven Couple |
| Kaia | Steel cuirass (11) | Plate boots (9) | Low-Poly Anime Style Knight |
| Briar | Forest leathers (12) | Ranger boots (10) | Assassin-female |

AvatarStyle appends choices to existing fields. Preserve the numeric IDs for saved appearances and keep the material entries in data/registry/clothing.toml in sync. Wardrobe.h caches meshes by piece and base. CharacterRenderer skins the meshes with the avatar and hides covered lower legs for the boot sets. The source textures retain their colors. Maple and Indigo use [secondary cloth motion](garment-fitting.md) on loose panels. Armor and boots follow the skeleton. Test crouches and extreme proportions for clipping. Amber samples the iris inside the existing eye shape so blinking, gaze and speech still use the game face.

#### Rebuilding the wardrobe

Use the supplied archive revisions only. Unpack assassin-female, annie-anime-girl-2, low-poly-anime-style-knight and elven-couple-psxps1-style into separate folders named assassin, annie, low and elven under one private directory. Preserve source and textures subfolders. From the repository root with Node and sharp available run `node tools/avatars/wardrobe.cjs <private-directory>`. The converter uses source-specific FBX arrays, GLB primitives, connected components and coordinate cuts. Changing export order or units requires revisiting those selections. It simplifies the scout meshes, retains UVs and writes one weighted triangle stream per piece and base plus shared PNGs.

Run hair_test from the repository root and inspect each preset from both sides in the creator. Keep data/avatars/wardrobe/ATTRIBUTION.txt with the converted assets in client packages. The dedicated server skips the visual directory. Keep the original archives outside Git.

### Beach presets

Mica - lagoon pairs Open Boardwalk with a teal Reef bandeau. To build your own, choose Design > Layers > Outerwear > Open Boardwalk, then Outfit > Base / swim. Try Surf two-piece or Reef bandeau. The swatch below Base / swim controls the main color and the trim dye controls the edging. Set regular tops, jeans and Lower to None for a clear view of the swimsuit. The original Boardwalk blouse keeps its solid trim insert.

![Closed blouse, open blouse over Reef and Surf, and Reef on its own](images/lagoon.png)

Mica - boardwalk combines a silver bob, round ears, Boardwalk blouse and shorts, a pendant, a thigh band and cream leg warmers. Solana - reef uses Reed fall hair, a gold-edged bandeau and fishnet stockings. These two presets are available in the creator without spawning additional vendors.

- Hair > Crown > Round ears uses crest 4. The rim follows the hair palette and the inner panel uses the accent dye. It attaches to the head, independently of the natural and pointed ear options.
- Base / swim adds Surf two-piece (5) and Reef bandeau (6). Top color sets the base and Design > Dyes > Trim controls piping. These are opaque body layers following the existing sports and bandeau masks.
- Legwear adds Fishnet stockings (7) and Fishnet tights (8). Right leg 0 mirrors the main choice, 8 and 9 select the new masks independently.
- AvatarLibrary derives the indexed masks once per base during load. Wear order stays legwear, base, denim, then mesh garments. There is no new transparent draw pass. Check UV joins and motion in the creator when changing masks. Test with hair_test.

### Mica artwork and attribution

The client includes an adaptation of SickMayo's [low-poly Nazrin](https://sketchfab.com/3d-models/nazrin-as-a-shortstack-gyaru-low-poly-da4c7d3b7f7643a4b05c02d024796ff4) from the supplied archive. Extract source/gyarunazrin.zip into a private directory. From the repository root run `node tools/avatars/boardwalk.cjs "path/to/extracted/source"` and restart. The converter checks the exact FBX revision, extracts 448 triangles with per-corner UVs and copies the pixel atlas and six half-face frames to data/avatars/boardwalk. Keep ATTRIBUTION.txt with the converted files in Git and client builds. The server excludes this visual pack. The [model metadata](https://api.sketchfab.com/v3/models/da4c7d3b7f7643a4b05c02d024796ff4) lists CC BY 4.0. Check the [Touhou fan guidelines](https://touhou-project.news/guidelines_en/) separately for underlying character rights before public distribution.

Outerwear 8 includes sleeves and pendant. Lower 6 includes the thigh band. The original garment shares faces with skin, so AvatarPieces replaces the imported chest skin tones with the trim color and extends denim over the exposed leg edges. The blouse uses [torso surface fitting](garment-fitting.md) and separate sleeve weights. The shorts follow pelvis and thighs. These are skinned pieces. They do not have independent cloth simulation. The creator retains its own hair, ears, shoes and leg warmers.

Eyes 25 (Boardwalk) uses the original iris setting. The half sprites mirror around each socket and inherit skin and iris colors. Cat mouth uses the imported smile at rest. Speech uses the game's mouth frames. Other iris designs select the standard eye sprite path. Without local art the display falls back to the crop jacket, pleats and standard eyes. Run hair_test with and without the pack.

### Work apron

Outerwear 7 uses the Ranger cloth hem weights. Fabric colors the shirt, Apron colors the bib and skirt, and Trim picks out the pocket and edging. The Apron channel shares the hair accent. Applying just the outfit also copies this color, so dyed hair can change. Use a plain base top for a clean fit.

### Ranger tunic

Choose Outerwear > Ranger tunic in the creator. Archer pairs the tunic with ankle boots and leather boot tops. The front chevrons follow the torso and hem weights. The cross-body strap, buckle and hem are part of the garment. Weapons and shields remain equipment.

Outerwear value 6 uses ranger_tunic in data/registry/clothing.toml. AvatarPieces fits bands around the torso and shares spine weights with the diagonal strap. The closed hem uses twelve cloth drivers. Fabric controls the body, trim controls the edging, accent colors the harness, quiver, gloves and leather boot tops, and metal colors the buckles. Test front and angled views for exposed shoulders and check hair_test and npc_test after changing the fit.

### Archer customization

- Hair > Cut > Ranger sweep uses separate motion guides for two tapered side locks and the short tied tail. The cap and bangs stay attached to the head.
- Design > Trim > Ears selects natural, pointed or long pointed ears. Skin color drives the outer facets and inner fold. A hair-covering helmet hides the tips. Face-only preset loads include ears.
- Design > Trim > Back > Quiver displays a leather case with three fletched arrows on the upper spine. The arrows are cosmetic. Equipping a pack hides the quiver. It does not grant a bow or ammunition.
- Design > Layers includes Leather gloves and Leather boots under Boot tops. Gloves use the hand mesh and wrist weights. Boot tops use the leather material in clothing.toml and pair with ankle boots. Gauntlets and equipped boots override these cosmetics until removed.

Ranger sweep uses cut 14, quiver uses Back 4 and leather boot tops use gaiters 3. Ear length and gloves follow the existing tint groups at the end of look_style. Missing fields read as zero. Keep the old field order when adding new options. Run hair_test and npc_test from the repository root. Check a front view, both shoulders, the back and a running pose.
