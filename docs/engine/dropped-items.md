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
| `treasure` | Hangs at waist height (over water, just off its top, coming up from the bottom if it was left there), turning and glowing, lighting the ground. Stays until someone walks into it, and doesn't slide to you. |
| `coins` | As `ground`, glinting, and it slides to you from a little further off. An enemy's coins. |

## Which kind a drop is

1. The code that drops it can say: `GroundItems::drop(item, count, at, away, "treasure")`.
2. If it doesn't, the item can: `drop_as = "treasure"` in `items.toml`.
3. Otherwise it's `ground`.

Three things are treasures today: the prize at the end of the
[fountain's course](../world/corruption.md#the-far-island-and-its-course),
what a boss leaves, and a loot chest's finds. Give any NPC `prize = [ { item = "...", count = 1 } ]` in
`npcs.toml` and those float where it falls, once, whoever beat it
(`Simulation::prizes`). Every boss has one: the Mushroom King his spellbook, the
Crypt Lord his greatsword, the Storm Summoner the Storm Warhammer, the Flame Tyrant
the Inferno Blade. To try either kind, use the console:
`drop <item> [count] [ground|treasure]`.

## Coins

Eddie, 2026-12-22: "Let's do the coin for all the enemy types in the vertical slice", each worth about what a fish sells for. In npcs.toml,
`coins = [least, most]`: that many, by chance, wherever and however it falls. They jump out as `coins`; a boss's float as a `treasure`, beside its prize. What
something summoned drops: nothing, and a [wisp's](wisps.md) echoes neither.

| As | Coins | Who |
|---|---|---|
| a common fish (3) | 2 to 4 | wolf, ground viper, Mushnub, slime, Fishling |
| an uncommon one (8) | 6 to 10 | the bandits, Bladefang, the rune wolves, will-o'-wisp, the evolved Mushnub |
| a rare one (20) | 15 to 25 | the hammer bandit, Fishman |
| a legendary one (60) | 50 to 70 | Bandit Captain, Mushroom King, both serpents, the fountain's champion, Storm Summoner, Flame Tyrant |

A snake of the viper swarm has one or none: about 10 for all twenty. These are the types, so a wolf or a bandit met anywhere has them.

## Chest finds

A chest the world put there with a loot table (a bandit stash, a village chest, a
crypt's) floats everything in it out the first time anyone opens it: its loot is
rolled then and each find hangs as a treasure in a ring above the chest, with a
notice "its finds float out" (Eddie: "Everything floats out"). The chest is then
empty, and opens as a chest from then on. A chest a player built, one already
opened, and a dev world's showcase open as chests. The code is
`GameSession::burstChest`, called on E at home (main.cpp) and by the server for a
client's "open" (`ServerHost::container`), so it's the same on a server.

## How rare

Each item can have a rarity, `rarity = "<id>"` in `items.toml`, from the
`[[rarity]]` list in `drops.toml`: common (grey), uncommon (green), rare (blue),
epic (purple), legendary (gold). Each has a colour, and the glow and light its
drops get at least. A drop's glow and light take the rarity's colour when it's
above common. The item card names it in its colour. A fish without one takes its
catch rarity from `fish.toml`. Anything else is common. Now (Eddie: "Our magic
weapons should be rare the rest common", "Fire fists can be uncommon"): the Storm
Warhammer, Inferno Blade and Ice Staff are rare, the Fire Fists uncommon.
The code is `drops::rarityOf` (game/Rarity.h).

## When the world they lie in closes

Items lying in an instance when it closes aren't lost. A
[pocket](../world/corruption.md) is a copy of the land it was cut from, so its
items go to the same place there. Inside any other instance they come out of the
gate home, tossed from the arch (`PortalDirector::rescueGround`, run from
`beforeRemove` while both worlds are still open). An item over ground that isn't
loaded yet waits where it is instead of falling (`GroundItems::loaded`).

## The register of items on the ground

(Eddie, 2026-12-20: "Make sure a registry keeps track of items on the ground.")
Every world has one `GroundItems` (world/GroundItems.h, on `GameSession::ground`, stepped by the Simulation).
Everything that leaves an item lying about drops it there: chopped wood, a broken chest's contents, a boss's
prize, a thrown can, the console's `drop`, and a player dropping from their pack. Each item on the ground is one
record: the item, how many, its kind, where it is and how it's moving, how long it's lain there, and who dropped
it. How it behaves comes from its kind in drops.toml; the record holds only where that has got it (ground ones
fall and bounce through the voxels, hanging ones sink to their height). `GroundItems::all()` lists them.

## Dropping from your pack

(Eddie, 2026-12-20: "We need a way to drop items.") In the inventory:

- **Drop key** (`drop_item`, Q) over a slot: drops one. With Ctrl: the whole stack.
- **Drag a stack out of the windows** and let go: drops it (a right drag: half of it).
- **Click a slot**: its card stays up beside it, with **Drop one** / **Drop all** (or **Drop** for a single
  item) and, for food, **Eat**. The controller reaches these buttons like any other. Click elsewhere to close it.

A drop is a request (`WorldRequest` Op::Drop: how many, from which slot), done in your own world or by the
server (`WorldActions::dropItem`, checked in `ServerHost::allowed`), so it works the same on a server. It's
tossed a little ahead of you, the way you're looking, as one stack. You don't pick your own drop straight back
up: it's yours again once it lies still and you've stepped out of its reach. Anyone else can take it at once.

## Eating from the menu

Food can be eaten in the inventory too: the interact key (E) or a double click over it, or the card's **Eat**.
It's the same eat request as eating from your hand (Op::Eat).

## A new kind

Add a `[[drop]]` to `drops.toml`. The keys, with what each means, are at the top
of that file: whether it falls, how high it hangs, its turning, size, glow,
light and sparks, how long it lasts, and how near you must be to take it.

## How it works

- `game/DropKinds.h` reads the kinds. `world/GroundItems.h` holds and moves the
  drops, and saves them with the world (`drops.dat`, each with its kind).
  `world/Woodcutting.h` (felled logs) drops its wood into it.
- `render/DropRenderer.h` draws them. An item with a held model shows that model.
  Any other shows its menu picture, cut out and given some thickness. Blocks are
  drawn as small blocks.
- **On a server** the drops are the server's. It sends each client those within
  320 voxels when something about them changes (`Msg::Drops`). The client only
  draws them, and the server decides who picks one up.
- Settings > Item glow: Plain leaves treasures hanging and turning without the
  glow, the light or the sparks.

Tests: `woodcut_test` (both kinds, saving, a player's own drop), `net_test` (dropping, seen and taken on a server; items left in a pocket), `king_test` (a boss's prize), `boss_test` (every boss's prize, rarities, a loot chest's finds), `portal_test` (items left in a crypt come out of the gate).
