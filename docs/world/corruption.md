# The golden pole and the corruption

## Encounter skies

The world clock keeps running. The golden pole selects a fixed red moon
during the spread, in the pocket and until the return wall sinks. Regular
nights still have their blue moon. This is a client lighting override.
SkyState supplies light direction, terrain shadows, fog and ambient colour.
Sky.h paints the moon. The ring, mist and surface tint belong to corruption.

Edit data/registry/encounter_skies.toml and reload with F6. Values are
`day`, `night`, `red_moon`, `purple_moon` and `world` (use the current clock).
The first matching source wins, checked each frame.

1. While a pole's corruption runs: the pocket's own line in [triggers] (its
   portals.toml id, as ember_pocket = "purple_moon"), else golden_pole.
2. In [npcs], the first matching living enemy in the local player's active
   encounter list, keyed by NPC type. Combat and search count.
3. In [instances], the current dungeon type from portals.toml.

For example, setting storm_summoner = "night" under [npcs] gives a
standalone fight a moonlit sky. With the pole active its rule takes priority.
Other triggers can use Registry::lookup on the triggers table. No clock
or save changes are required. These rules depend on local encounter and
realm state. No additional network messages are sent.

A moon's colours are EncounterSky.h `moonPaint` (the disc, its glow, the
clouds) and `redMoon` / `purpleMoon` (the light, horizon and ambient).

## The second pole: the Flame Tyrant

(Claude, 2026-12-19; Eddie: "For the landmark, I want another golden pole.
This should create a similar boss instance. Instead create a purple sky and
but keep the red mist veil. This boss should use the asmon skin and a fire
sword with similar abilities to the hammer".)

Another golden pole stands on Vertical Slice 2's rare landmark, in the Glimmer
meadow (SliceGenerator `isPole2`; Eddie: "The rare landmark that sometimes
spawns when an extra road is spawned in slice 2"). Only maps with that trail
have one, about one seed in four (4, the trip portal's, and 5 do; 7 doesn't);
a world opened at the Glimmer portal always does, its pole about 100 voxels
from the gate home. That gate is copied into the pocket as plain blocks, so
it's no way out. Everything below is the same for it, except:

| | The big lake's pole | The rare landmark's pole |
|---|---|---|
| Structure (structures.toml) | `golden_pole` | `golden_pole_ember`, with `pocket = "ember_pocket"` |
| Pocket (portals.toml) | `corrupted_pocket` | `ember_pocket` |
| Sky | red moon | purple moon. The ring, the mist wall and the ground stay red |
| Boss (npcs.toml) | Storm Summoner, 900 HP | Flame Tyrant, 750 HP, the Asmongold creator preset at 1.6 times normal size |
| Weapon | Storm Warhammer | Inferno Blade ([combat](../engine/combat.md) "The Inferno Blade") |

The Flame Tyrant fights with the same rules as the Storm Summoner: an opening
roar and Flamefall; at two thirds of its health it stands immune while
`inferno_eye` (44 voxels, 10 s) burns down and `inferno_rain` pillars fall all
over the pocket; then faster, with a last phase at one third.

A pole says which pocket it opens with `pocket` in structures.toml (none:
`corrupted_pocket`), so a third one is a structure, a `[[dungeon]]` and a boss.
A world runs one corruption at a time: touch another pole meanwhile and it
only hums. Poles already beaten are kept in `State::spent` (corruption.dat
`spent x y z`) and stay cold while the others still work. A slice whose
rare landmark already had its stone post keeps the post: open a new one.

## The fountain

(Claude, 2026-12-20; Eddie: "one of our remaining landmarks be a fountain.
Activating means a pocket island will be created like with our boss fights. No
sky effect change this time. The grass should turn a bright green in the circle
like neighborhood grass.") The first step of the spell shrine (ROADMAP "The
spell shrine"). Its first door leads to [a far island](#the-far-island-and-its-course), its second to [the sky
rooms](#the-sky-rooms), its third to [the duel](#the-duel).

It stands on landmark 3 of both Vertical Slices (SliceGenerator
`FOUNTAIN_LANDMARK`, structures.toml `shrine_fountain`) and works as a pole
does, with the pocket `fountain_pocket`:

- **The sky stays the world's** (encounter_skies.toml `fountain_pocket =
  "world"`). Both sides keep one time of day, so nothing jumps as you cross.
- **The grass turns a bright, even green** as the circle spreads, and all over
  the pocket. Only grass: the ground, the blades and the far land take it from
  shaders/paint.glsl `grassAt` (uniforms `uLawn`, `uLawnPal`). Trees, paths and
  flowers keep their colours.
- **A big clearing** (Eddie: "trees around the fountain cleared so we have a
  big clearing around it. Trees on the edges of the island can remain"):
  portals.toml `clearing = 250`, voxels from the middle with a ragged edge.
  Trees, bushes, logs and stones rooted inside it are left out of the copy
  (`TerrainGenerator::clearTrees`), so only the pocket loses them.
- **The mist is white**, the ring pale green.
- **No boss.** The fountain in the pocket is a copy of plain blocks, so
  GameSession `tickCorruption` makes a record for it (`StructureManager::adopt`).
  Touch it in there to go home. Until something can be won, leaving doesn't
  spend it (`State::again`). `portal corrupt win` ends it as won: spent.
- The water's jet is structures.toml `spray` / `spray_at`: an emitter any
  structure can have, drawn within 200 voxels when particles are on.

### The far island and its course

(Claude, 2026-12-20; Eddie: "This door will go to an island visible in the
distance ... The portal should go to the far island, that way the player will
see the original island when they look back. The end of the platforming island
should go high up above the original one.")

- **The way out** is one of the 4 compass directions from the fountain: the one
  with room for the whole course inside the world and the lowest land in the way
  (`pocket::Course::choose`). Trees are cleared in a lane that way, 45 voxels
  either side of the middle and widening, so the island shows from the fountain.
- **The door** stands at the edge in a limestone arch on a paved platform, shut
  until opened. While it's open its doorway is a portal to the arch on the far
  island, 1500 voxels out. You come out still heading outward. Shut it and the
  portal's gone; the far arch is then just an arch.
- **The stones** start beside the far island, curve round and come back over the
  sky, climbing about 300 voxels on the way. There are about 40: as many as it
  takes to get home. Gentle jumps come first, running ones later. No gap is over
  80% of a sprinting jump, nor a step up over 12 of the 15 a jump reaches
  (corruption_test checks this). Every 7th is wider with a paved rim: a place to rest.
- **Falling** 70 voxels below where you last stood puts you back on the last
  place to rest, unhurt. Off the fountain's own island it still kills.
- **The end** hangs straight over the fountain (Eddie: "directly above the
  original so you can drop down"). Step off and you land on the island, unhurt.
  It has a glowing obelisk and a prize floating over a plinth: one of
  portals.toml `course_prizes`, put there once ([dropped items](../engine/dropped-items.md)).
  Taking it wins the pocket ([choosing a door](#choosing-a-door)).
- **Light under it.** In a pocket with a course, 120 voxels of open air under
  something and the ground is in full daylight again (`LightTable::skyGap`).
  Without this the end would leave the fountain in the dark.

It's made by the pocket's generator from one line in its world.vxrp (`course=`:
worldgen/PocketCourse.h), so a server, its clients and the far view agree. The
platform, the arch, the lane and the stones that hang over the island go into the
copied chunks. GameSession
`tickCourse` keeps the door, its portal (kind `course`), the prize and the falls. The far view is the sky world's (render/SkyFarView.h): it's drawn
through the portal too. Settings > Sky far view off leaves the islands out until
you're near. A pocket in a world too small for a course has no door.

To try it, in the pocket: console `portal corrupt door`, `open` (opens or shuts
the door), `far`, `end`.

**A pocket's look and words are data** (portals.toml, any `type = "pocket"`;
F6 rereads it). Left out, each is the golden pole's:

| Key | What |
|---|---|
| `course_distance` | how far out the far island is, at least (voxels; 0: no island, no door) |
| `course_rise`, `course_prizes` | how high its stones climb, and the items one of which waits at the end |
| `arena_distance`, `arena`, `arena_prizes` | its [sky rooms](#the-sky-rooms) |
| `duel_distance`, `duel`, `duel_prizes` | its [duel](#the-duel) |
| `clearing` | how far round the middle its trees, bushes and stones are cleared (0: none) |
| `blood` | 0 to 1: how red all the ground turns |
| `lawn = ["#base", "#tip"]` | its grass turned these colours |
| `ring`, `mist`, `mist_night` | the ring's glow, the wall of mist by day and night |
| `say_touch`, `say_busy`, `say_cold`, `say_end`, `say_gone`, `say_fall` | what's said at each step |

### The sky rooms

(Claude, 2026-12-21; Eddie: "We originally discussed having 3 challenge doors. We already have 1. Put a second one in
another cardinal direction. This should be a door into another sub world with the floating dungeon rooms with skyboxes
as we discussed. These can be a set of combat challenges with a prize at the end.")

- **The second door** stands at the island's edge, facing another of the four ways out than the far island's
  (`pocket::Arena::choose`). It has the same paved platform, arch and cleared lane, and is shut until opened. Open,
  it's a portal into the first room.
- **The rooms** float far out that way, 1100 voxels past the door and then one every 420, each a little higher. A
  room is a paved floor 64 voxels across on a hanging rock, with a lamp on each of four pillars and an arch at each
  end. It's walled round in [sky walls](dungeons.md#skybox-blocks), 56 voxels high, so it seems to float alone in open
  sky and nothing beyond it shows: not the island, not the other rooms. Each room has its own sky while you're in it
  (portals.toml `arena`: the first at night, the second under the red moon, the third the purple).
- **The fights.** Walk in and the first wave comes, in the far half of the room. Beat a wave and the next comes a
  breath later. Beat the last and the far arch becomes a portal to the next room. What's said ("Room 1 of 3",
  "Wave 2 of 3") goes to everyone in the pocket. If everyone leaves (or dies) part way, the room's fighters go and it
  starts again next time. Rooms won stay won, and their arches stay open (corruption.dat `arena`).
- **The end.** Winning the last room puts its prize on a plinth in the middle (one of portals.toml `arena_prizes`,
  once: corruption.dat `arena_prize`; taking it wins the pocket). It also opens the room's far arch home:
  you come out of the second door's arch on the island, on its outer side, heading out.
- Every portal here keeps your heading (they all face the way out), so what you see through one has the sky of
  where you stand.

The rooms are made by the pocket's generator from the same `course=` line as the far island (its `A ...` part:
worldgen/PocketArena.h), so a server, its clients and the far view agree. GameSession `tickArena` runs them: the door,
the portals (kinds `arena_in`, `arena0`, `arena1` ...), the waves and the prize. A pocket made before this has no second
door: open the fountain in a new slice.

To try it, in the pocket: console `portal corrupt rooms` (to the second door), `open rooms` (opens or shuts it),
`room <n>` (into room n), `won` (the room being fought, won).

| Key (portals.toml) | What |
|---|---|
| `arena_distance` | from the second door to the first room's middle (voxels; 0: no second door) |
| `arena` | the rooms in order, at most 6: `{ sky = "night", waves = ["slime slime", "mushnub mushnub"] }`, each wave a list of npcs.toml ids fought together. The number of rooms is fixed when the pocket is made; the waves can change any time (F6) |
| `arena_prizes` | the items one of which waits in the last room |

### The duel

(Claude, 2026-12-21; Eddie chose "A duel" for the third door.)

- **The third door** stands at the island's edge facing a third way out, not the far island's or the sky rooms'
  (`pocket::Arena::choose` with both left out). It's the same arch and platform. Open, it's a portal into one sky
  room 900 voxels out, built like the [sky rooms](#the-sky-rooms) and under the purple moon.
- **The champion** (npcs.toml `fountain_champion`) steps forward as you come in: sword and shield, plate armour,
  650 health, a boss's health bar, faster at half health (`style = "boss"`, `phase`). Leave, or die, and it goes; it's
  there again next time.
- **Beat it** and the prize waits on the plinth in the middle (one of portals.toml `duel_prizes`, once; taking it wins),
  and the far arch leads home, out of the third door's arch on the island.

The duel is a set of rooms like the sky rooms (`pocket::Arena`, tag `D` in the `course=` line; the sky rooms are `A`),
run by the same code (`GameSession::tickRooms`), with its own state (corruption.dat `duel`, `duel_prize`) and portals
(`duel_in`, `duel0`). Its keys are the arena's: `duel_distance`, `duel` (its one room, one wave of one champion; more
rooms or more fighters work too), `duel_prizes`. Console, in the pocket: `portal corrupt duel` (to its door), `open
duel`, `duel in` (into its room), `won duel`.

### Choosing a door

(Claude, 2026-12-21: the three doors as first planned, the door you pick is your challenge.)

- **What each offers.** Come within 24 voxels of a door and you're told what waits beyond it ("Beyond this door:
  Martial Staff."): the one item of its list it will give (portals.toml `course_prizes`, `arena_prizes`,
  `duel_prizes`, picked by the pocket's seed), the same item its end puts out.
- **Opening one chooses it.** The first door opened is the pocket's choice (corruption.dat `chosen`: 1 the far
  island, 2 the sky rooms, 3 the duel). Open another and it shuts itself again: "This door is sealed. You chose
  another." The chosen door can be opened and shut as you like.
- **Taking its gift wins.** When the chosen challenge's prize is picked up (`GameSession::giftTaken`, which follows
  the treasure by its record id: a treasure hovers 8 voxels over where it's put), the pocket is won: "The fountain's
  gift is yours. The garden fades...", and 3 s later it closes and you're home, the fountain spent (like a beaten
  pole: it's a `State::finish` with the phase Done). Leaving any other way, before that, the fountain can be used again.
- Its words are portals.toml `say_offer`, `say_chosen`, `say_sealed`, `say_won`.

## Golden pole sequence

The Vertical Slice's last fight. A golden pole stands on a stone pedestal at
landmark 5, by the big lake (the chart's `ring` landmark: SliceGenerator `isPole`). Touch it and the ground round it is taken out of
the world, one chunk at a time, into a *corrupted pocket world*: the same land,
blood red, floating in a red sky. Its boss waits there. Beat the boss and you're
put back where you stand, and the land is itself again.

Eddie's design (2026-12-17), built by Claude. New pockets use the Storm Summoner.
Existing pockets retain their saved boss ID.

## Storm Summoner prototype

The storm_summoner NPC uses the shared Hasan preset at 1.6 times normal
scale and the player's Storm Warhammer. Stats are 900 HP, 300 stamina,
180 base poise (540 after combat scaling) and 2 armour. Test in a spare
world with spawn storm_summoner 1 40 followed by mode survival.

- Above 600 HP the boss faces its target and roars for 1.6 seconds on
  first engagement. It closes to melee range for Storm Hammerfall, then
  mixes swings, follow-ups and the hammer's lightning heavies.
- At 600 HP the boss cancels its swing, refills poise and stands immune.
  After one second a gold ring warns of a 44-voxel radius strike. Leave
  the ring within ten seconds. Smaller blue circles throughout the pocket
  give 1.25 seconds to move. Each half-second wave rolls eight positions,
  including one near the current target when possible. Rain avoids the
  centre warning and stops early enough to finish before the main bolt.
- The main bolt drops immunity immediately. The boss roars for 1.6 seconds
  while vulnerable and then attacks 25% faster. At 300 HP it retains that
  speed and uses the existing phase-three recovery without a second storm.
  Tune storm_transition in npcs.toml and storm_eye / storm_rain in
  ground_effects.toml. Outside a pocket, tests use a 120-voxel home radius.
- opening_roar is an opt-in duration for NPC combat. The local animation
  lifts the weapon and opens the mouth. Its timer isn't sent over the network.
  No new rewards or summon mechanics. See boss_test and corruption_test.

## What the player sees

1. **The pole.** Aim at it: "Golden Pole  E: touch". Touch it.
2. **The spread** (8 s, portals.toml `spread_seconds`). The sky and the light
   turn blood red at once, all over the slice (Eddie: "an abrupt transition of
   the sky globally turning red"). The ground turns red out from the pole as
   the land is copied, chunk by chunk in a spiral. Out at the circle (radius
   320 voxels, about 107 ft) a ring glows on the ground with a low band of red
   mist on it, both slowly growing.
3. **The circle is complete.** "The mist rises": over 1.6 s the mist climbs
   out of the ring into a tall wall that hides everything past it (Eddie: "a
   ring on the ground where the mist will be and then have it slowly grow then
   dramatically rise and transport you"). Anyone inside is moved into the
   pocket world where they stand, behind the wall. The land there is a copy
   and the same wall stands on that side, so the switch can't be seen; then it
   sinks back into the ground over 2.5 s, showing the red void past the rim.
4. **From outside**, the circle is a standing wall of red mist. Walk into it
   and you're in the pocket world (the same trick: the wall sinks after).
5. **In the pocket world** the copied land is a floating island: a rim of
   96 voxels past the circle, its underside cut away into a ragged cone
   (deepest under the pole, a thin lip at the edge), over a red void. The boss
   rises 40 voxels from the pole. There is no way out: beat the boss, or die
   and respawn somewhere else. Dying offers the portal you came through into
   the world the pocket came from (crossing into the pocket doesn't count as
   travel: portals.toml `respawn_portal = false`); with no such portal, a
   spot just outside the circle on your side of it, on dry land (main.cpp
   `pocketWayOut`). The fight stays open to walk back into. If the world it
   came from closes (its own clock), the pocket closes with it and you go to
   the main world ([dungeons](dungeons.md) "Pocket worlds"). Fall off the
   island and you die once you're past the deepest its underside could reach
   below where you last stood (main.cpp `pocketFloor`), straight to the death
   menu, as in the sky world's void. The pocket has no distant-terrain view:
   all of it is near, and a height map drew the floating island as a blob with
   walls hanging down to the world's floor. No roaming monsters spawn in a pocket
   (WorldSaveManager `getRoamingSpawns`): its boss is alone there.
6. **The boss falls.** "The corruption breaks." The pocket closes 15 s later
   (portals.toml `after_boss`). The wall rises round you over its last 2 s,
   you're moved back into the slice where you stand, and there the wall sinks
   and, over the next 5 s, the red fades into midnight; the pole is spent
   ("The pole is cold"). Then the big lake turns to light ("The glowing lake").
   Anything left lying in the pocket (the boss's prize, something
   dropped) is moved to the same place in the world it was cut from;
   what lay outside the copied circle comes down by the pole
   (`PortalDirector::rescueGround`).

(What all of it sounds like: [Sound](../engine/sound.md#the-golden-pole).)

## The glowing lake

Eddie, 2026-12-21: "after defeating the final boss and the pocket clears, the big lake should turn to glowing water. Same
ring out effect as the grass should overtake the water." And: "make it midnight when the red sky ends ... could we fade the
red into midnight?"

1. **Home, and midnight.** The slice's clock is set to the hour in portals.toml `ends_at` as the pocket closes
   (`GameSession::pocketSkyEnds`), behind the wall. Once the wall is well down, the red sky, its light and the red ground
   fade together into the night (main.cpp `corruptRed`; `SkyRenderer::drawFading` draws the two skies one over the
   other, each with its own moon).
2. **The ring.** Six seconds after you're back (`State::GLOW_WAIT`) a bright ring runs out from the beaten pole at 85
   voxels a second. Where it crosses the lake the water behind it is lit from inside: bright by day, a lamp by night, its
   web brighter still. It lights the shore and whoever's near it, and from below the water glows round you.
3. **It stays.** The lake keeps its light for good (corruption.dat, the `lake` and `glow` lines) and has fish of its own:
   fish.toml `lakes = ["big_glow"]` ([Fishing](../engine/fishing.md#the-glowing-lake)). About two bites in three are the [sea serpent](../engine/chain-bodies.md): no reel
   window, it comes straight up from under the bobber. One at a time.

- Only a pocket that was won does it, and only one whose entry names a lake: `lake` (its key on the map) and
  `lake_colors` (the deep, the bright). The second pole and the fountain have none, and leave the hour alone.
- The colour ([Water](../rendering/water.md#the-glowing-lake), with pictures) is shaders/glowlake.glsl, read by the near water (chunk.frag) and the distant land's (far.frag), over the
  lake's own circle and height (`SliceGenerator::lakeCircle`, `lakeWaterAt`).
- Settings > World > **Glowing water**: Plain keeps the lake's new colours but lit like any water.
- On a server the lines go with the realm's state, and each game runs the ring's clock between.

## How it works

```mermaid
flowchart LR
  T[touch the pole] --> C[realm.create: a pocket instance]
  C --> S[Spreading: chunks copied in spiral order on workers]
  S --> O[Open: the pocket world opens]
  O --> X[inside the circle: moved across where you stand]
  X --> B[the boss falls: finishInstance]
  B --> R[the instance closes: moved back, Done]
```

**One record, two worlds.** `corruption::State` (world/Corruption.h) lives on
each `GameSession` and is saved as `corruption.dat` in the world's folder:

| Field | In the world it began in | In the pocket world |
|---|---|---|
| `phase` | None, Spreading, Open, Done | Open (until the boss falls: Done) |
| `pocket` | false | true |
| `centre`, `radius`, `rim`, `underside` | the pole and the sizes (portals.toml) | the same |
| `instance`, `world` | the pocket's instance id and world name | the instance and world it came from ("" = the realm's main world) |
| `boss`, `bossSpawned` | | the NPC fought there |

**The pocket is an instance.** portals.toml has a `[[dungeon]]`
`corrupted_pocket` of the new world type `pocket` (worldgen/PocketGenerator.h:
a generator with no ground at all). `menu = false` keeps it off the gates'
menus. Touching the pole calls `Realm::create` with the size of the world it
came from, so the two line up voxel for voxel.

**The copying** (`GameSession::beginCorruption` / `tickCorruption`,
Corruption.cpp `Spread`): the chunks touching a circle of radius + rim + 16 are
put in spiral order (`corruption::spiral`: by ring, then by angle round it). As
the spread's clock moves on, the share of chunks it has reached is started on
worker threads (at most half the cores at once). A loaded chunk is copied as it
is now (its sections' run data, edits and all); one that isn't loaded is read
through the world's `chunkSource()` (its file, else the seed). Each copy is cut
(`corruption::cut`) and saved into the pocket's `chunks/` folder. The world it
came from is never changed.

**The cut.** Each column of a copy: past the disc's ragged edge (radius + rim,
plus or minus 14 voxels of noise) it's emptied; inside, everything more than a
depth below the surface is emptied, the depth falling from `underside` (150)
under the middle to 8 at the edge, with noise. The surface comes from the
generator's `getSurfaceY`.

**The red and the mist are drawn, not built** (shaders/corrupt.glsl, included
by fog.glsl and by the far terrain, tree impostor, prop and roof shaders). Two
uniforms from `FrameLight::corruptA / corruptB`, set in main.cpp each frame:

- `corruptA`: the pole's x, z, how far out the ground is red, the mode (0
  none, 1 the ground going red round the pole, 3 a pocket world: all red);
- `corruptB`: the circle's radius (the ring and the wall stand on it), the
  wall's top (y), the ring's glow (0..1), how much wall there is (0..1).

The ground is turned blood red keeping its brightness (`corruptColor`, `corruptMist`), and
the ring is a glowing band on it at the radius, widening with its glow. The
wall is a shell `CORRUPT_WALL` (48) voxels thick outside the radius, opaque
(`CORRUPT_DENSITY` 0.2 a voxel): the line from the eye to each fragment is
cut against the two cylinders, and the length of it inside the shell thickens
the mist, which fades over the `CORRUPT_FADE` (40) voxels under its top. Its
top is what moves: the sky shader does the same for the sky behind it
(render/Sky.h). The ring's ground height is the average of 32 points on it,
worked out when the pole is touched (`State::ringY`, `ring` in corruption.dat).

What main.cpp sets, by phase:

| Where | The wall's top | How much | The ring's glow |
|---|---|---|---|
| spreading | the ring's ground + 6 to + 34 over `spread_seconds` | 0.25 to 1 | 0.15 to 1 |
| just complete | rising to 260 over the pole over 1.6 s (`corruptRise`); the crossing waits for it | 1 | 1 |
| open, later | risen | 1 | 1 |
| in the pocket | risen just after you cross, sinking to 80 under the ground over 2.5 s (`corruptWall`); rising again over the instance's last 2 s | 1 | 1 |
| back home (Done) | sinking over 2.5 s, the red with it | 1 | fading |

The sky and the light: main.cpp reddens the frame's `SkyState` (zenith,
horizon, sun glow, sky light, ambient) by `State::skyAmount()`, so the haze,
the far land and the light all follow; the sky shader reddens painted skies too
(`SkyRenderer::red`).

**Crossing** (main.cpp `tickCorruptionHere`, single player). When the spread
is done the world's `corruptionOpened` is set and the pocket world is opened
(`Worlds::open`). Its chunks over the whole disc, round the pole, are kept
meshed (the far sides' `want` map, `meshRadius` (radius + rim) / 128 + 1) from
radius + 200 of the pole, and in the pocket the world it came from likewise:
when you cross, that streamer becomes the main one, so nothing inside pops in. Inside the circle, once the pocket's chunk
under you has been loaded for 0.75 s, `crossCorruption` moves your body with
`Worlds::transfer` (no turn: the same spot), `switchFocus` swaps the worlds,
and the realm's `here` becomes the pocket. Going back is the same, from the
pocket's `PortalDirector::closeHere` hook when its instance closes: you're
moved back, the world it came from is marked Done, and the instance is removed
the next frame. If it closes while you're elsewhere, the world it came from
notices the instance is gone and turns Done itself.

**On a server** (2026-12-18) the same happens on `RealmServer`: the touch is a
`Msg::Gate` "pole x y z", `PortalDirector::touchPole` is shared with single
player, the state reaches the clients with the realm's text, and
`RealmServer::tickCorruptions` / `evacuate` / `respawnOptions` do the crossing,
the way back, the fall and the way out ([Multiplayer](../engine/multiplayer.md)
"The golden pole").

**The boss** (`GameSession::tickCorruption` in the pocket): once the ground by
the pole is loaded, `boss` is spawned 40 voxels from the pole; when no living
NPC of that type is left, `finishInstance` starts the after-boss clock.

## Tuning

All in data/registry/portals.toml, `[[dungeon]] id = "corrupted_pocket"`:

| Key | Default | What |
|---|---|---|
| `radius` | 320 | the corrupted circle (the ring, its wall, the crossing) |
| `rim` | 96 | the floating rim past it |
| `spread_seconds` | 8 | touching the pole to the switch (Eddie: 5-10 s, by feel) |
| `underside` | 150 | the disc's depth under its middle |
| `boss` | storm_summoner | the NPC fought there (npcs.toml) |
| `after_boss` | 0.25 | minutes from the boss's fall to going back |
| `respawn_portal` | false | crossing in and out doesn't set your portal respawn |
| `ends_at` | 0 | the hour it is back home once it's won and closed (0 midnight; leave it out: as it was) |
| `lake`, `lake_colors` | big, two blues | the lake that turns to light once it's won |

The colours are in shaders/corrupt.glsl (`corruptColor`), main.cpp
(the sky's `redden` hues) and render/Sky.h.

## Console

Add `2` at the end of any of these for the second pole, `3` for the fountain (`portal corrupt tp 3`);
without a number, touching means the nearest pole standing.

`portal corrupt` touches the golden pole in this world (with no pole built yet, it takes you to its site first; run it again there); `portal corrupt tp`
stands you by it (or at its site, where it rises as you come); `portal corrupt
state` says how it's going; `portal corrupt win` (testing) fells the pocket's
boss. `portal corrupt lake` (testing) turns the big lake to light, or back.

## Not yet

- **The boss.** Replace the temporary appearance and develop the later phases.
- **Whether the other landmarks gate the pole**, and what winning gives.
- The mist is a flat colour; a little drift in it would read better as mist.

Test: `corruption_test` (the spiral, the cut, corruption.dat, the copying, the
pocket world type, portals.toml); on a server, `net_test` "the golden pole on a
server" (the touch, the spread, the crossing, the way out, the boss, back home).
