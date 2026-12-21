# Swimming

Deep water is swum in, not walked through. Eddie (2026-12-21): "Maybe it's better to put in swimming mechanics first.
We already have animations for swimming. If we add white foam on the surface of the water around where the player
intersects the surface it can make a convincing interaction. I think players should have to hold a in order not to
sink."

## How it works

Each physics tick, `VoxelPhysics::probeWater` looks up the water column at the body. It sets three fields on `Human`:

- `waterDepth`: how far the surface is above the feet (0 when dry).
- `waterTop`: the height of the surface.
- `swimming`: on once the water is over the chest.

Water here means any fluid block that doesn't glow, so lava is never swum in.

| Water | What happens |
|---|---|
| Over the ankles, under the chest | **Wading:** walking, slower the deeper it gets, down to `WADE_SLOW` of the speed |
| Over the chest (`SWIM_DEPTH`, 62% of the body's height) | **Swimming** (`VoxelPhysics::swimTick`) |

While swimming:

- **Hold jump (A on the pad, Space on the keyboard) to stay afloat.** The body rises to float with its feet
  `FLOAT_DEPTH` (74% of its height) under the surface, so the head and shoulders are out. Let go and it sinks at
  `SINK_SPEED`, down to the bottom. Holding it from below brings it back up at `RISE_SPEED`.
- **Strokes** go at `SWIM_SPEED` (16 vox/s), or `SWIM_SPRINT` (24) when sprinting. Walking is 30.
- **No attacks, rolls, dodges or jumps.** An attack under way when the body goes in is dropped.
- **Climbing out:** afloat, with jump held, swim into a bank no higher than `CLIMB_OUT` (5 voxels) over the water,
  and the body is lifted up onto it. `Human::climbedOut` keeps it out of the swim until it lands, or falls back.
- **NPCs and beasts keep afloat on their own**, since they have no button to hold.

It stays swimming a little shallower than it started (2.5 voxels), until it stands on the bottom, so it doesn't
flicker in and out at the line.

All the numbers are at the top of `Human` (`src/entity/Human.h`, "Swimming").

## The look

- **Clips:** `anim_map.toml [locomotion]` `swim_idle` (`Swim_Idle_Loop`, treading water) and `swim`
  (`Swim_Fwd_Loop`), blended by speed in `CharacterAnimator::clipTargets`. The clips' root lies low, so
  `swim_lift` (inches) raises the drawn body. Without it the body would be hidden under the water.
- **Foam where the body meets the water** (Eddie: "The intersection between the player and water surface should
  be traced and a white foam should fill that part of the waters surface and a bit out from the player"). Each
  frame, after the bodies are drawn, every body standing or swimming in water within 30 voxels of the camera is drawn
  again, from straight above, into a small mask (`render/WaterMask.h`: 256 texels over 64 voxels, centred on the
  camera). Each body is cut to a band 0.6 of a voxel above and below its own water's surface, by the view's near
  and far planes. What's left is its outline at the waterline:
  - Filled, where it lies along the surface (a swimmer's back and arms).
  - Drawn again as lines (`glPolygonMode` lines, no faces culled: `CharacterRenderer::maskPass`), for the upright
    parts. Seen from straight above those are edge-on and wouldn't fill.

  The water's shader (`chunk.frag`, `uBodyFoam` on texture unit 24) reads the mask at its own point. It turns white
  over the outline, and out from it through the mask's blurrier mip levels (about one and two and a half voxels).
  Drifting noise breaks the edge up, and a thinner broken ring sits a little further out. It works with every water
  look, for players, people and monsters.
- Settings > World > **Water foam** turns it off (`Settings::bodyFoam`, settings.toml `body_foam`).
- Going in from a fall throws a splash (particles.toml `water_splash`, from `fx::Particles::watch`).

## Multiplayer

The held jump button goes up with the player's input (`HumanIntent::jumpHeld`, bit 32768 of the input flags, protocol
26), so the server swims the body the same as the client predicts it. A client works out the water for its copies of
other bodies from its own world (`IPhysics::probeWater`, called in main.cpp's puppet sync). That gives them their swim
clips and foam, with nothing more on the wire.

## Testing

`swim_test` cuts a deep pool and a shallow one in the flat test world, and checks:

- sinking without the button, floating up with it
- the stroke speed
- no jump or attack in the water
- climbing out onto the bank
- wading speed
- an NPC floating up on its own
- the held button on the wire

Test scripts can hold the button with `float 1` (and `float 0`).

## Still to come

- Breath and drowning: under the water, nothing runs out yet.
- An underwater look for the camera.
- Swimming sounds.
