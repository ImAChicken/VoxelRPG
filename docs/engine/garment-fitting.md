# Garment fitting

## Check a look

Open Presets, select Mica, then open the outfit controls. Set **Fit view** to Wireframe to see the lines of the blouse over the body. This bypasses the Boardwalk coverage band. Other existing masks for shoes, suits and base layers still apply. Bone weights shows the strongest influence in each region of the wear mesh. Blue means pelvis or spine, green means another skeleton joint, red means an extra animation driver and white means no influence reaches 180 of 255. The same colors apply to accessories that share the wear batch.

Fit view belongs to the preview character. It stays active across tabs so you can adjust the body, rotate to the side and try poses in Moves. Return to Normal to judge textures. None of these settings are saved with a preset or sent over the network. Scripts can use `charfit 0`, `charfit 1` and `charfit 2` respectively.

![Normal, wireframe and bone-weight previews of Mica](images/fit-views.png)

From left to right, Normal, Wireframe and Bone weights. The debug colors also show hair and accessories batched with generated clothing.

## How the torso fits

The importer preserves UVs and garment topology. `AvatarPieces::layers` fits those vertices when the avatar is built or clothing is reloaded. In `src/character/TorsoSurface.h` the constructor transforms body vertices with avatarMove and the same sculpt operation as the renderer. It groups torso triangles into 32 vertical bins between pelvis and neck. Arm triangles are excluded.

Each eligible vertex supplies its height and radial direction. A horizontal ray selects the outermost intersection and interpolates joint weights from the hit triangle using barycentric coordinates. The strongest four influences are normalized to 255. The binding is temporary. The resulting rest position and skin weights stay in the uploaded mesh. Normal animation uses the existing skin shader without per-frame ray tests.

A second sample comes from the hull of the torso and visible inner layers. This bridges nearby contours and provides clearance when an undershirt is present. A missed ray uses the hull and existing joint weights. The approach assumes a continuous, roughly radial torso. Loose sleeves, open fronts, buckles and overlapping folds need their own treatment.

![Mica at the two bust limits before and after surface fitting](images/fit-mica.png)

The first pair shows the previous blouse at the minimum and maximum Bust settings. The second pair shows the same settings with surface fitting. Use the side silhouette to check that the garment can contract as well as expand.

## Registry

Edit `data/registry/clothing.toml` and reload with F6. Invalid ranges reject the whole update. The previous valid table remains active.

| Garment field | Meaning |
|---|---|
| fit | 0 to 1. On supported shirt panels, 1 allows full contraction to the target. Smaller positive values preserve more of a loose silhouette. Zero disables the surface pass. |
| thickness | Radial clearance in metres from 0 to 0.08. The suit uses this value for its shared torso rings. |
| tension | 0 follows the sampled surface and 1 bridges to the support hull. Inner layers force hull clearance. |
| cover_low, cover_high | Optional pair of normalized heights between pelvis and neck. The low bound must be smaller. Use only inside a completely opaque band. |

The renderer skips a body triangle only when all three vertices qualify for the coverage band. Coverage uses rest heights and dominant torso joints. Test all bases before enabling a band. Fabric spring, travel, gravity, damping and wind drag remain material properties.

## Supported pieces and limits

- Boardwalk outer 8 uses full fitting. Trim replaces the skin pixels from the donor chest with a fabric inset. The pendant has its own clearance. Regenerate `mesh.txt` with the current boardwalk.cjs so pendant faces use part 4. Keep the existing shorts and thigh-band IDs.
- Open Boardwalk (outer 13) shares the fitted blouse mesh and pendant. It cuts out the donor skin texels on the upper atlas only. Keep the coverage band disabled, otherwise the swim layer disappears with the masked torso. Both color and normals passes discard the same pixels. The body retains its own swim texture and shape underneath.
- Sailor crop and Harbor shirt use partial contraction. The sleeves retain their arm drivers. At the Trail shorts overlap, fade all non-pelvis weights into the waistband. Assuming only two weights here causes distortion.
- The tailored suit retains shared rings for its placket, lapels and tie. Its thickness is adjustable. Rigid armor keeps its authored shape.
- Maple and Indigo sleeves, the Maple skirt and the haori use the existing ClothSim. Wardrobe.h splits a share of a parent joint's influence onto a moving copy of that joint in the private upload mesh. The cached asset remains immutable. Allow four drivers for the skirt and two per sleeve pair or coat. If the palette lacks room, keep the original weights. The renderer draws these pieces after library hair to avoid overwriting its matrices.
- Maple and Indigo use wardrobe::fitPanels on shaped upload copies. The chest follows the torso with a gradual transition at the shoulders and sash. The haori leaves another 26 mm of space over the shirt. Keep the rest of the garment on the original rig, especially open folds. Forest leathers and plate armor still use their base-specific fitting. There is no general cloth self-collision or automatic masking of every layer.

## Regression checks

Run `build/bin/Release/hair_test.exe` and `build/bin/Release/hub_test.exe` from the repo root. Check Mica on each base, including both ends of Bust on the first two bases and Chest on the other two. Check the Harbor shirt with Trail shorts and an undershirt. Inspect Aki and Ren with Preview wind set to Gusts, then try a crouch and raised arms. Verify the normal view after switching back. A passing weight test cannot detect all visible clipping.

See [avatar assets and conversion](avatars.md) for the source archives and required attribution.
