# Fishing

Eddie, 2026-11-28: something like Stardew's without copying it, playable with little focus.

## What you do

1. **Cast.** Hold use to wind up, let go to throw. The bobber floats where it lands; on ground it's reeled back in.
2. **Wait.** Small twitches mean nothing. A bite is a hard dip with a splash, a rumble and ripples: use within a second
   hooks it. Settings > **Fishing**: Relaxed hooks it for you, and makes the next part easier.
3. **Reel.** A round pool opens with the fish in it. Steer the lit arc onto the fish and hold use: the bar fills while
   it's inside, and drains while it isn't. Full, it's caught; empty, it got away.

Every step of it has its [sound](sound.md#fishing), down to the jingle for a legendary one.

Not everything opens the pool. Junk comes straight up, and so do entries marked `reel = false`.

## What bites

Everything that can is an entry in `data/registry/fish.toml`: fish, `[[junk]]`, `[[chest]]` and `[[monster]]`. When the bobber lands the game
reads the spot once (`fishing::Spot`): the kind of water, the biome, tagged blocks nearby, the time of day, which lake.
The entries that fit it are the table, and one is picked by `weight`.

```mermaid
flowchart LR
    bobber --> spot["Spot: water, biome, time, lake"] --> fits["entries that fit"] --> pick["one, by weight"]
    pick --> fish["fish or chest: the reel pool"]
    pick --> up["junk, or reel = false: straight up"]
    pick --> monster["monster: the reel pool, then it leaps out"]
```

- **A lake can have its own table.** The slices' lakes have keys (`starter`, `big`, `mystery`, `lake1` to `lake3`). Where any fish lists the
  lake's key, only fish that list it bite there. Junk and chests without `lakes` still come up.
- **Bait** scales the rarer ones' chances and is used up by a bite; **a lure** shortens the wait and wears.
- **The journal** keeps what you've caught and your biggest.

The full list of keys, with what each does, is at the top of `fish.toml`. F6 reloads it.

## Monsters on the line

A `[[monster]]` is an NPC (`npc`, from `npcs.toml`) that bites like a fish. Landed, it comes out of the water at you
(`Simulation::landMonster`). Two keys change how:

| Key | Default | What |
|---|---|---|
| `reel` | true | false: no reel pool, it comes up as it's hooked |
| `one` | false | true: it doesn't bite while one of it is alive in that world |

## The glowing lake

![The sea serpent, straight up from under the bobber](images/serpent-on-the-line.jpg)

Eddie, 2026-12-21: "There should be a high chance of pulling up the serpent. It skips the minigame for now, just pulls it
up from the bobber."

When [the big lake turns to light](../world/corruption.md#the-glowing-lake) its key becomes `big_glow`, once the ring
has passed the bobber. That's a new table: Glowfin, Lantern-Eye, Moonfish and Golden Trout, and the
[sea serpent](chain-bodies.md#on-the-line) on about two bites in three (`weight = 130`). While it's up, only the fish
bite; beaten, it can bite again.

## On a server

The rod runs on your own machine, so there's no waiting for the server. What it changes is the server's: a catch is a
request (`game/FishRequest.h`), which checks the rod, the reach, the water and that this catch can live there, then gives
the fish, rolls the chest or spawns the monster.

## Where it is

| File | What |
|---|---|
| `data/registry/fish.toml` | everything that bites |
| `game/Fishing.h`, `.cpp` | the rod, the bite, the reel pool, the picking: no drawing |
| `ui/FishingView.h` | the pool, the catch card |
| `main.cpp` `fishSpot`, `fishingFrame` | reading the spot; the bobber and line |
| `game/Journal.h` | the journal |

`fishing_test` checks every table (each lake has something to catch, every item exists), plays the reel pool, and rolls the
glowing lake's bites. In test scripts `fishreel <item or npc>` puts one on the line. After adding a fish, run
`python3 tools/gen_roasted_fish.py` for its roasted meal.
