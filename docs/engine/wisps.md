# Will-o'-wisps

![Leading you off; its echoes lighting up round you; the fight](images/wisps.jpg)

Eddie, 2026-12-22: "Will o wisps is good. Let's do that."

A light by the trail at night. It does you no harm there. Come near and it drifts off into the dark, a little ahead of you, and it's
your own choice to follow. They're the first enemy that isn't a straight fight.

## What it does

| | |
|---|---|
| By the trail | hangs about its place, a small bell now and then |
| You come within 36 voxels | off it goes, about 30 ahead of you, at your pace. Fall behind and it waits, coming back a little. Leave it (120 voxels, 6 s) and it goes home |
| At its haunt | up to 300 voxels off, on dry, fairly level ground, as far from any trail as it can find. It turns from green to pink, and three echoes light up round you |
| The fight | they drift round you, and one at a time makes its move (below). Get 130 voxels from the haunt and they let you go |
| Struck by the trail | it turns there and then |

**Its moves.** Each begins with a flare, the warning.

- **The dart**: 0.6 s, then straight through where you stood. A guard stops it, a roll lets it by.
- **The flame**: thrown, slow enough to step out of its way; it sets you alight.

Its move done, it hangs there spent for 0.75 s: the moment to hit it. Then it goes out and lights up somewhere else round you. While it's
out nothing touches it.

**The way to win**: the one that led you is the bigger, brighter light. Put it out and the echoes go with it. An echo has 0.3 of its health.

**What it leaves**: 6 to 10 [coins](dropped-items.md#coins) where the one that led you went out, about what a catch sells for (Eddie, 2026-12-22: "It should be a
similar value to selling a fish"). The echoes leave nothing.

## Where they are

Along the slices' trails, from dusk to dawn only (`when = "night"` in [trail_spawns.toml](../world/trail-spawns.md)). They go with the dawn, even in
the middle of a fight. To see one: `time night`, `trail tp start-lake2 0.5` in Slice 3, or `spawn will_o_wisp`.

## Changing it

In npcs.toml, `[[npc]] id = "will_o_wisp"`:

| Key | |
|---|---|
| `wisp.echoes`, `wisp.echo_health` | how many light up with it, and their share of its health |
| `wisp.notice`, `wisp.haunt` | how near you come before it goes, how far off it leads |
| `coins` | `[least, most]` |
| `wisp.ring`, `wisp.every` | how far off they drift round you, seconds between their moves |
| `body.color`, `body.lights` | its colour leading you, and turned on you |
| swings `dart`, `flame` | their damage, and how often each is picked (`weight`) |

The flame is the spell `wisp_flame` (spells.toml), the lights' flames are `wisp_calm`, `wisp_angry` and `wisp_out` (particles.toml), the sounds
`[cue.wisp_*]` (sounds.toml). With **Settings > Particles** off only the core is drawn; with **Settings > Rune glow** plain it lights nothing.

## In the code

- `npc/Wisp.h`: the rules, the states and the timings. `Npc::wisp`; an echo's has `lead` set.
- `sim/SimulationWisp.cpp`: `wispTick` runs them (their brains are left out: NpcManager::tick). `wispFly` steers round what's ahead.
  A dart is an ordinary swing whose clock is held until it reaches somebody, so guards and rolls work as with any other.
- `render/WispView.h`: how each looks this frame, from what every body says of itself (in a fight, gone out as `crouching`, its swing, its
  health), so a server's look the same without anything new on the wire.
- Echoes are never saved. Test: `wisp_test`, and the night in `trail_test`.
