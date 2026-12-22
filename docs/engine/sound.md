# Sound

Everything you hear in the world comes from a place in it: a footstep from the foot, a hit from where it landed, a voice from
the mouth. Only the menus and music on your own player don't.

```mermaid
flowchart LR
    game["bodies and events"] --> director["SoundDirector: what makes a sound, when"]
    director --> bank["SfxBank: a recording, or made from noise and tones"]
    bank --> engine["AudioEngine: distance, direction, walls, water"]
    engine --> ears
```

| File | What |
|---|---|
| `audio/SoundDirector` | watches bodies and events each frame: steps, landings, swings, hits, water, barks, the wind |
| `audio/Moments` | watches everything else: menus, finds, ATV engines, the golden pole |
| `audio/Sfx` | makes an effect from noise, tones and bubbles, by kind and material |
| `audio/AudioEngine` | the mixer: places each sound, muffles it through walls (`audio/Acoustics.h`), plays it |
| `data/audio/materials.toml` | how each material sounds, and how much of it stops a sound (F6 reloads) |
| `data/audio/sounds.toml` | recordings to use instead, by kind and material |

An effect with a recording plays it; one without is made in code. To give one a recording, put the files (`.ogg`, or
`.wav`) in `data/audio/sfx` and name them in `sounds.toml` as `[<kind>.<material>]`, or `[<kind>.any]`:

```toml
[stroke.any]
gain = 0.45
files = [ "water/a.ogg", { file = "water/swim_freestyle.ogg", from = 0.5, to = 1.0 } ]
```

- One is picked at random each time. With four or more, a small one (a light hit, a small splash) takes from the first half
  of the list and a big one from the second.
- `from` and `to` (seconds) take a piece of a file: one stroke out of a recording of four.
- `pitch` plays them higher and quicker (1.3) or lower and slower (0.8).
- `loop = true` goes round until it's stopped.

They're all read as the game starts (about a quarter of a second).

**Licences.** The repo is public, so anything in `data/audio/sfx` is given to whoever looks. Only public domain (CC0)
sounds go in: most "royalty-free" packs allow use in a game but not this. Each set has its licence beside it
(`LICENSE_Kenney.txt`, `LICENSE_Kenney_Interface.txt`, `LICENSE_Water.txt`, `LICENSE_Spells.txt`).

## In water

Eddie, 2026-12-22: "We need swimming sounds."

| Kind | When |
|---|---|
| `plunge` | a body falls in. The faster it's going, the longer and deeper the splash |
| `stroke` | swimming: one every 14 voxels of the way, louder at a sprint; a slow quiet one treading water; a blade swung in the water |
| `wade` | each step in water you can stand in, instead of the footstep; louder the deeper it is |
| `dive`, `surface` | your head going under, and coming up; climbing out onto a bank drips too |
| `under` | a low bed for as long as your ears are under water |

These are recordings: a CC0 pack Eddie found, and 40 seconds of a CC0 recording made under water
([Underwater Ambience](https://freesound.org/s/482167/) by Tim_Verberne) for `under`. The strokes and steps are cut out of longer
takes, and each plays a little higher or lower than the last.

The versions made in code are still there, for when a recording is taken out. Water has no note of its own. What you hear is the hole a body makes closing (a low swell), its edge tearing (a hiss) and
the air it traps (bubbles: small ones high, big ones low), so that's what `Sfx.cpp` builds these from.

**Ears under water** (`AudioEngine::setUnderWater`, whenever the camera is below the surface): the world and the ambience lose
everything over 750 Hz and a third of their loudness, easing in as you go down. Water between you and a sound then stops
muffling it, since you're both in it. Music on your own player isn't touched.

**The [sea serpent](chain-bodies.md)** splashes where its body breaks the surface fast (rising, leaping, falling back), sized by how fast and
how thick it is there. Swimming along, its humps roll through the surface all the time, so that's a low churn
instead (`SoundDirector::serpent`). The moon serpent's jet, wave and whirlpool have their own (`[spell_hit.serpent_jet]`, `[spell_hit.wave]`, `[spell_hit.whirlpool]`: lentikula's water). It has takes of its own (`[plunge.serpent]`), played slower.

The same code runs for everyone in water, so you hear other players and people swimming too.

## Fishing

Each moment has its cue, `[fishing.<cue>]` in `sounds.toml` (`fishCue` and `reelTurns` in main.cpp):

| When | Cue |
|---|---|
| The cast, the line running out, the bobber landing | `cast`, `line`, `plop` |
| A nibble, a bite, the hook going in | `nibble`, `bite`, `hook` |
| Reeling, for as long as you hold it | `reel` (a loop) |
| The fish slips out from under your arc as you pull | `drag`, at most every 3 s |
| Landed | `out`, then `caught`, `rare` (chests too) or `legendary` |
| A monster on the line | `breach` |
| It got off the hook, or got away on the reel | `off`; `snap`, then `escaped` |

The jingles play on you, not in the world (Settings > Sound > **Menus**).

## Menus and finds

Eddie, 2026-12-22: "Anything else with missing sounds". Every menu sounds the same way without knowing it: the screens
already tell `ui/PadNav.h` where their buttons are, for the controller, so it can also say what was done, by pad or
mouse (`takeCue`). A new screen gets its clicks by using `drawButton` or a `hovered()` helper, as it must for the pad.

| Cue | When |
|---|---|
| `click`, `back` | a button; one named Back, Close, Cancel or Resume |
| `move` | onto another button |
| `slide`, `choice` | a slider moved, a `< value >` changed |
| `open`, `close` | a menu from play, and out of it; `chest_open`, `chest_close` for a chest |
| `coins` | your coins changing at a shop, a market or the bank |
| `cook` | a Cook or Roast button |
| `pickup`, `find` | picking something up, a little higher the rarer; epic or legendary gets the jingle |

Eating, drinking, and planting or watering have sounds too (`SoundDirector::onRequest`).

## Spells

A spell can sound three times. Each looks for the spell's own set first, then its school's (`fire`, `frost`, `shock`,
`arcane`, `wind`, `nature`), so a new spell sounds right without any work and can be given its own later:

| When | In `sounds.toml` | Without one |
|---|---|---|
| It leaves the hand | `[cast.<id or school>]` | a whoosh |
| It lands (`SoundDirector::spell`) | `[spell_hit.<id>]`, `[spell_hit.heal]` for anything that heals, `[spell_hit.<school>]` | a crack for lightning, a soft burst for the rest |
| It's held on (`SoundDirector::channel`) | `[channel.<id or school>]`, a loop, then `[channel.<…>_end]` as it's let go | nothing |

- **The Arcane Beam** (Eddie, 2026-12-22: "Maybe a laser channeling spell"): it's a spell you hold, so it lights, burns for as long as the button's
  down, and dies away. All three are pieces of one recording.
- **Lightning out of the sky and pillars of flame** are ground effects, whichever spell, weapon or boss calls them:
  `[spell_hit.bolt]` and `[spell_hit.pillar]`, deeper and louder the wider they strike.
- A fan of sparks landing together sounds once, and so does a rain of bolts at any one moment.
- Being revived has its own, `[cue.revived]`.

They're all lentikula's packs (CC0). Those recordings build up for as much as a second before they strike, so each file is
cut to begin just before it: `sound_test` checks that they all strike within a fifth of a second.

## The ATV

Each ATV someone's riding has an engine: one loop (`[engine.atv]`), played faster to rev it. It climbs through four
gears with its speed, dropping back at each change, and races when the wheels leave the ground. Speed is worked out
from how far it moved, so other people's sound right on a server too. The recording is an outboard motor standing in. For a
real engine, put a steady idle there: the game does the revving.

## The golden pole

Made in code (`Sfx.cpp`), so it needs no files. `Moments::pole` watches [the corruption](../world/corruption.md)'s state and plays on a change:

| Moment | Sound |
|---|---|
| Touching the pole | `omen`: a low, clashing cluster and the pole itself, struck |
| The red spreading | `rumble`: a loop, rising till the circle's complete; quieter in the pocket until it's won |
| The wall rising, and crossing either way | `mist` |
| The boss falling; the red fading into midnight; the ring reaching the lake | `shimmer`: a chord of light, climbing |

The fountain's pocket opens with `shimmer` in place of `omen`, and rumbles softly. Calling up the Spectral ATV uses `shimmer` too.

## Still silent

The bow, a parry, portals, fights starting and being won, dying, bonfires, waterfalls outside the Caribbean, and the sea serpent's voice. A weapon's swing is still the generated whoosh, and so is the cast of a fire, frost or nature spell.

## Checking it

`sound_test` makes every effect in every material, checks the water ones (a big splash is longer and deeper than a small one, the
underwater bed loops without a click) and runs the mixer on a pretend device. `SOUND_OUT=<folder> sound_test` writes the water
sounds out as `.wav` files to listen to. In test scripts `soundlog 1` prints each effect as it plays; `usehold <frames>` works the rod, `usebook <book> [frames]` casts
a spell and holds it, and
`fishbar 1` (or `0`) ends a reel.
