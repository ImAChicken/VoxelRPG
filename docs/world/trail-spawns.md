# Trail spawns

Enemies in the Vertical Slices don't roam. They wait at set places along the
roads and trails, so each trail can be tuned by itself. Wolves are the main
enemy in the first two slices, [bandits](../engine/combat.md#people-who-fight-the-bandits) in
Slice 3. Everything is in `data/registry/trail_spawns.toml`.

## Names

Every road and trail is named by the places it joins, the one nearer the start
first:

| Name | The trail |
|---|---|
| `starter-lake1` | the first slice's, from the starter lake to Lake 1 |
| `start-lake1` | Slice 2's, from the beach you arrive on to Lake 1 |
| `lake2-big`, `lake2-mystery` | on to the big lake, the mystery lake |
| `big-ring` | the road round the big lake |
| `spur`, `spur-2` | the short ones to the portal and (Slice 2) the shack |

The names come from the map, so a slice on another seed (or Slice 3 at another size) has its own set.

## A spawn

```toml
[[spawn]]
worlds = ["slice"]
trail = "lake2-big"
at = 0.32
npcs = { wolf = 2, wolf_blade = 1, wolf_rune_fire = 1 }
```

| Key | |
|---|---|
| `worlds` | `["slice"]`, `["slice2"]` (the Glimmer start too), `["slice3"]`. Left out: any |
| `trail` | its name, or a pattern: `"start-*"`, `"*-ring"`, or `"*"` for every trail. A trail goes by the spawns that name it most closely, a world's own first, and only those |
| `at` | how far along, 0 (the end nearer the start) to 1. The landmarks are all at about 0.5 |
| `side` | voxels off the middle, + to the right going out from the start |
| `npcs` | any `npcs.toml` types and how many of each. `{}` keeps a trail quiet |
| `when` | `"night"`: only from dusk to dawn (roaming.toml's hours), as the [will-o'-wisps](../engine/wisps.md). Left out: always |
| `spread` | how far apart they stand (9) |
| `respawn` | seconds after the last one falls before they're back (600), and never while you're within 240 voxels. 0: never |

[Ground vipers](../engine/chain-bodies.md#the-ground-viper) lie singly or in twos in the grass a few steps off some trails, away from
the wolves, and one [viper swarm](../engine/chain-bodies.md#the-viper-swarm) waits near each map's big lake. As shipped, the trails out of the start have one wolf and then two, the next
ones threes and a rune wolf, and the trails to the big and mystery lakes whole
packs with a Bladefang.

Slice 3 is the bandits' country: one alone near the beach, then twos and threes with a shield or a bow behind, then gangs with the hammer
and the ice staff on the way to the big and mystery lakes. Wolves and vipers hold the stretches between. Its named trails are its portal's map
(seed 5, medium); the patterns after them fill whatever trails another seed or size has.

## Tuning in game

Edit the file and press **F6** (or `trail reload`), or stand where you want
something and use the console. `add` and `remove` write to the file and leave its
comments alone.

| Command | |
|---|---|
| `trail` | which trail you're on, how far along, and who waits on it |
| `trail list` | every trail here and its spawns |
| `trail add wolf 2 wolf_blade 1` | a group where you stand |
| `trail remove` | the nearest one on this trail |
| `trail tp lake2-big 0.4` | go there |
| `trail reset` | every group back now |

A change shows in worlds already begun: the old group goes and the new one
comes.

## How it works

`world/TrailSpawns.h` names the trails from the slice's chart (`trails::of`) and
turns the table into groups with places (`trails::resolve`).
`GameSession::tickTrails` looks twice a second. It places a group when a player
comes within 300 voxels, farther than bodies are drawn, each wolf on dry level
ground clear of trees. Who's alive, beaten or due back is kept in the world's
`sky.dat`. On a server the server does all of it, and an admin's `trail` command
changes the server's file.

Roaming spawns (`roaming.toml`) are a separate system and stay off in the slices.

Test: `trail_test` (`trail_test list` prints every trail and what's beside it).
