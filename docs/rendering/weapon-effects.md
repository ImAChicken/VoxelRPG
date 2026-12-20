# Elemental weapon visuals

The Storm Warhammer arcs between its crown points, the Inferno Blade
sheds embers along its edge, and Rimeheart releases ice flecks and mist.
All three use the existing particle, beam, and slash trail renderers.
Turn particles off to hide these effects. Use F6 to reload the profiles.

## Reuse an elemental impact

Choose a school key from `data/registry/elements.toml`. Fire sheds cinders,
frost scatters ice chips and leaves a longer cyan afterglow, and shock throws
short, fast streaks. The profile controls RGB light color, radius in voxels,
impact duration in seconds, and continuous glow strength.

- Weapons set `element = "frost"` in their held-model table below. A damaging
  melee hit emits the profile's burst and debris. Blocks and parries skip it.
- Spells use their existing school. Bolts light their surroundings while
  travelling. Area pulses illuminate their center. Spell hits keep their authored hit emitter and add debris
  and light. Damage notifications for casts do not trigger a second melee burst.
- Ground effects use the profile whose burst matches their `look.act` emitter.
  The flash starts when the effect fires, after its warning.
- For a new profile, use distinct burst IDs and reference existing emitter
  IDs from particles.toml for both burst and debris. Reload with F6.

Light pools are short-range, unshadowed shading on nearby surfaces and
characters. They do not rebake chunks, change gameplay light, or create
persistent terrain edits. Pool selection and attenuation are in LightPools.h
and shaders/terrainlight.glsl. A weapon uses its latest rendered wrist pose.

## Give a weapon a look

Add a table named after the item's `held_model` in
`data/registry/weapon_fx.toml`. Models shared by several items share a look.
Use the same local inches as the VXM point records. For example, a future
weapon with a crystalline tip could start with this profile.

```toml
[crystal_spear]
element = "frost"
start = [32, 0, 0]
end = [40, 0, 0]
mote = "weapon_mist"
accent = "weapon_crystal"
samples = 1
tint = [0.32, 1.05, 1.45]
```

- Place the endpoints along the blade, around the tip, or across the crown.
  The coordinates run along the shaft, toward the edge, then across the flat.
- Choose a primary emitter and optional accent from particles.toml. Samples
  span the endpoints at up to 30 bursts per second per sample (1 to 6).
  Accents run at one third rate until a swing. Focus and charge scale size.
- Tint colors the slash ribbon. Optional `arc = 4.0` adds a jagged bridge
  between endpoints, bending outward along the shaft. It pulses at rest
  and stays on through contact. The bridge uses depth-tested beam geometry.
- The rendered right wrist supplies turn and stretch on third-person players
  and humanoid NPCs within 160 voxels. Reload together with particles.
  Gameplay damage, status effects, and hit boxes are defined separately.
- Run hit_test for the built-in profiles. For a visual check, use
  `kit weapons`, draw the weapon, then compare idle, light and charged swings.
