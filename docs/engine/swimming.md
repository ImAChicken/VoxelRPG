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
- **Fighting is the air's set** (Eddie: "make the swimming combat set the same as the air combat set. Limited moves.
  More expected outcomes"), its clock at `SWIM_ATTACK_RATE` (0.6). Light is the weapon's air lights and their chain,
  without the lift they give in a jump. Heavy is its plunge. Spells go as they would in the air. An NPC's heavy is
  a light instead, so it doesn't dive to the bottom.
- **A plunge slows and stops in water deep enough** (Eddie). From a jump it goes in at full speed; once the water's
  over the chest it drops to a third every `PLUNGE_DRAG` (12) voxels, and under `PLUNGE_STOP` (12 vox/s) it's over,
  with no slam: about 37 voxels under the surface. Begun afloat it starts at `SWIM_PLUNGE` (60) and goes about 19
  down. If it reaches the bottom first, it slams as on land; so shallow water changes nothing. The same for every
  weapon's plunge.
- **No rolls, dodges, guards or jumps.**
- **Getting out: swim at it** (Eddie: "there's no easy transition out of the water"). When a bank or a step stops the
  body (it gets less than half as far as it meant to), it's lifted up onto it, jump held or not. Afloat, that's
  anything up to `CLIMB_OUT` (5 voxels) over the water. Under the surface it's a step of up to `STEP_OUT` (4).
  Standing on the bottom it also walks up single-voxel ledges as on land, so a sloping shore is just walked out of.
  `Human::climbedOut` keeps it out of the swim until it lands, or falls back.
- **NPCs and beasts keep afloat on their own**, since they have no button to hold.

It stays swimming a little shallower than it started (2.5 voxels), until it stands on the bottom, so it doesn't
flicker in and out at the line.

All the numbers are at the top of `Human` (`src/entity/Human.h`, "Swimming").

## The look

(How the water's own top is drawn, its waves and what floats on it: [Water](../rendering/water.md).)

- **Clips:** `anim_map.toml [locomotion]` `swim_idle` (`Swim_Idle_Loop`, treading water) and `swim`
  (`Swim_Fwd_Loop`), blended by speed in `CharacterAnimator::clipTargets`. The clips' root lies low, so
  `swim_lift` (inches) raises the drawn body. Without it the body would be hidden under the water. An attack's clip
  stands upright, so `swim_swing_lift` raises that one until the blade clears the surface.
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
- **The sea serpent's foam** (Eddie, 2026-12-22: "the serpent intersecting the water surface should also draw white foam
  on the surface"). It fights from further off than that mask reaches, so while one's near the mask is five times as
  wide (`WaterMask::WIDE`), with the same detail. Its outline is spread 1.6 voxels before the rest, since something that thick
  churns up more. On the [glowing lake](../rendering/water.md#the-glowing-lake) foam takes the water's light, so it's white at midnight too.

  ![The serpent's body going through the surface](images/serpent-foam.jpg)
- Settings > World > **Water foam** turns it off (`Settings::bodyFoam`, settings.toml `body_foam`).
- **Sounds:** [Sound](sound.md#in-water).
- Going in from a fall throws a splash (particles.toml `water_splash`, from `fx::Particles::watch`).

## Under the water

Eddie: "we need an underwater view as well. We should be able to see the same surface texture with a few additional
shader passes to make it look underwater". It's on in any water, whenever the eye is under the surface
(`FrameLight::underwater`, set in main.cpp).

- **The surface from below** is chunk.frag's (`uSubmerged` 2): the same web of foam as from above (`wvBlobs`, on the
  same clock and flow), with the sky and the shore showing through it overhead, and the foam round anyone up there.
  It writes its depth, so the blue stops at it. This needs Water: Waves.
- **Then the screen passes** (`render/Underwater.h`), once everything's drawn:
  1. Light shafts at a quarter of the size (`under_rays.frag`): 12 points along each line of sight, each followed back
     up toward the sun to the surface, where the same web is read. So the shafts hang from the pattern you see.
  2. The shafts blurred, across then up (`under_blur.frag`).
  3. The last (`underwater.frag`): a slow wobble, the web's light moving over the bottom and anyone's back, some of
     the baked light given back (it fades fast in water), blue thickening with distance, then the shafts.
- **The camera** goes under with the head in third person, and stays inside the water
  (`PlayerController::updateCamera`). A ray that starts in water passes through water
  (`VoxelPhysics::raycast`), so you aim at the bottom, not at the water round your eye; from above it still hits the
  surface, for fishing.
- **Your own foam** fades out within 11 voxels of the eye, or in first person you'd look over a slab of white.
- Settings > World > **Under water** has the plain way (`Settings::underwater`; the CPU preset uses it). Plain, only the
  Caribbean's own simpler fog is left ([Caribbean](../world/caribbean.md)).

## Multiplayer

The held jump button goes up with the player's input (`HumanIntent::jumpHeld`, bit 32768 of the input flags, protocol
26), so the server swims the body the same as the client predicts it. A client works out the water for its copies of
other bodies from its own world (`IPhysics::probeWater`, called in main.cpp's puppet sync). That gives them their swim
clips and foam, with nothing more on the wire.

## Testing

`swim_test` cuts a deep pool and a shallow one in the flat test world, and checks:

- sinking without the button, floating up with it
- the stroke speed
- no jump in the water; the air lights and their chain, slower than in the air, without a lift
- the plunge: spent in deep water, from the air and from afloat; slamming on a bottom in reach and in the shallows
- an NPC's heavy in the water is a cut
- aiming through the water from inside it, and at the surface from above
- climbing out: with jump held, without it, at a slant, up a sloping shore afloat and along the bottom
- wading speed
- an NPC floating up on its own
- the held button on the wire

Test scripts can hold the button with `float 1` (and `float 0`).

## Still to come

- Breath and drowning: under the water, nothing runs out yet.
