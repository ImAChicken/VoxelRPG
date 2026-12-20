# Dropped items

Anything lying in the world waiting to be picked up is a *drop*: wood from a
chopped log, what a broken chest held, an empty can, a reward. How a drop
behaves is its **kind**, an entry in `data/registry/drops.toml`
(F6 rereads it).

(Claude, 2026-12-20; Eddie: "There needs to be multiple dropped object
behaviors. One would just be falling on the ground. Another should be a floating
glowing and spinning to indicate an item waiting to be picked up.")

| Kind | What it does |
|---|---|
| `ground` | Falls, bounces and lies there. Slides to you when you come near. Gone after 10 minutes. |
| `treasure` | Hangs at waist height, turning and glowing, lighting the ground. Stays until someone walks into it, and doesn't slide to you. |

## Which kind a drop is

1. The code that drops it can say: `Woodcutting::drop(item, count, at, away, "treasure")`.
2. If it doesn't, the item can: `drop_as = "treasure"` in `items.toml`.
3. Otherwise it's `ground`.

Two things are treasures today: the prize at the end of the
[fountain's course](../world/corruption.md#the-far-island-and-its-course), and
what a boss leaves. Give any NPC `prize = [ { item = "...", count = 1 } ]` in
`npcs.toml` and those float where it falls, once, whoever beat it
(`Simulation::prizes`). The Mushroom King has one. To try either kind, use the console:
`drop <item> [count] [ground|treasure]`.

## A new kind

Add a `[[drop]]` to `drops.toml`. The keys, with what each means, are at the top
of that file: whether it falls, how high it hangs, its turning, size, glow,
light and sparks, how long it lasts, and how near you must be to take it.

## How it works

- `game/DropKinds.h` reads the kinds. `world/Woodcutting.h` holds and moves the
  drops, and saves them with the world (`drops.dat`, each with its kind).
- `render/DropRenderer.h` draws them. An item with a held model shows that model.
  Any other shows its menu picture, cut out and given some thickness. Blocks are
  drawn as small blocks.
- **On a server** the drops are the server's. It sends each client those within
  320 voxels when something about them changes (`Msg::Drops`). The client only
  draws them, and the server decides who picks one up.
- Settings > Item glow: Plain leaves treasures hanging and turning without the
  glow, the light or the sparks.

Players can't drop things from their own pack yet.

Tests: `woodcut_test` (both kinds, saving), `king_test` (a boss's prize), `net_test` (seen and taken on a server).
