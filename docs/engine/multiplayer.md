# Multiplayer: what runs where

Playing on a server (the dedicated `VoxelRPG-Server`, or a friend's game that is hosting) splits the game in two:
**the server owns the world and every player's things**, and each player's game (the client) shows it, predicts
its own movement, and asks the server for every change. This page says which side does what, how a change gets
made, and which features work on a server so far.

Code: `src/server/ServerHost.h` (the server's side of one world: clients, requests, snapshots), `src/server/RealmServer.h`
(several worlds and the portals between them), `src/client/ClientWorld.h` (the client's copy of a server's world),
`src/net/Protocol.h` (every message), `src/game/WorldActions.h` (`WorldRequest`, the one way the world changes).
Test: `net_test`, which runs a server and test clients in one program with no network.

## Who owns what

| Thing | Owner | How the other side hears |
|---|---|---|
| The ground and its edits, structures, chests | server | chunks and edits as they change (`ChunkData`, `Edits`, `Structures`) |
| Bodies: players, NPCs, monsters | server | snapshots 60 times a second (`Snapshot`); each client predicts its own player and corrects |
| Your pack, your bank, your fish journal, the lure and bait on your rod, the meals you've eaten, your mode | server | `PlayerState`, sent whenever the server's copy differs from what the client last had (meals to 5 s, so it isn't every tick) |
| The world's plans (the hammer's Build tab) | server | `Plans`, the whole of them (`PlanManager::write`) when they change; the client's copy is never built from |
| ATVs | server | `Atvs` with every snapshot while there are any; the one you ride is also stepped by your game (see "The ATV") |
| Talking to an NPC | server | `Talk` both ways (see "Talking") |
| Your look (the character screen) | you | sent at join (`Hello`) and when you change it (`Look`) |
| The rod's cast, bite timing and reel window | client | what it lands goes to the server (see "Fishing") |
| Menus, the camera, sound, the MP3 player | client | not sent |

A client may **rearrange** its pack (drag items, pick what's in hand, set loadouts). That goes up as `Loadout`, and
the server takes it only if it holds exactly the same items (`proto::applyLoadout`). Anything that **adds or removes**
items must be a request instead, or the server refuses the arrangement and sends its own pack back. This is why
cooking or selling on a client used to look as if it worked and then undo itself.

## Making a change: requests

Everything that changes the world or your things is a `WorldRequest` with an `Op`. In your own world it's done at
once (`WorldActions::act`). On a server the client sends it (`Msg::Request`). The server checks it
(`ServerHost::allowed`: you're alive, you carry the item, it's in reach, you're not too fast) and then runs the same
code. When it refuses, it says why in a `Notice`, which the game shows like any message.

| Op | What | Server's check |
|---|---|---|
| `Break`, `BreakCube`, `Place`, `Door`, `Hoe`, `Blast`, `AxeHit` | the world's voxels and doors | the right tool, in reach |
| `Piece`, `Blueprint` | building with the hammer | the hammer, in reach, paid for |
| `Farm`, `Eat` | farm plots, eating | the item carried |
| `Rest` | a bonfire or bed: healed, your respawn spot | it's there, within 14 voxels |
| `Craft` | cooking at a pot, field crafting and roasting at a fire (`game/CraftRequest.h`) | a pot, or a fire you can rest at, within 14 voxels |
| `Shop` | the fish market, the bank, a trader (`game/ShopRequest.h`) | that station (and that trader) within 14 voxels |
| `Fish` | a catch landed, a bite, fitting a lure, baiting the hook (`game/FishRequest.h`) | a rod carried, the bobber in reach and on water, the catch lives in that water |
| `Ride` | getting on (`mode` 1, the ATV's id in `name`) or off (0) an ATV | its seat within 16 voxels, nobody on it (`Simulation::mountAtv`) |
| `Plan` | one Build tab edit as a line of text (`game/PlanRequest.h`) | a hammer carried; within 256 voxels of your body |

A new player action that changes things gets an `Op`, its code in `act()` (or a function the server calls), its check
in `allowed()`, and a line in the table above. If it needs new fields on the wire, write them in `proto::request`
and raise `proto::VERSION`. A client and server of different versions refuse each other, with both version numbers
in the message.

## Menus that change your things

The cooking pot, roasting, field crafting, the market, the bank and traders each have a menu (`ui/CookScreen.h`,
`RoastScreen.h`, `MarketScreen.h`, `BankScreen.h`, `TradeScreen.h`). Each has a `send` hook that `main.cpp` sets while
you play on a server. With it set, a button sends the request instead of changing the pack. The menu shows
"cooking…" until the server's `Notice` arrives ("made 2 Fish Stew", "you need to be at a cooking pot"), then shows
that. The new pack (and bank) arrive with the next `PlayerState`.

## Talking

`E` on an NPC sends `Talk "open <id>"`. The server checks the NPC is within 16 voxels and free. Then it holds the NPC
for you, the same menu lock as in single player, so nobody else can talk to it meanwhile. It answers:

- `line <id> <text>`: what the NPC says (`game/Dialogue.h`, from the server's village life and clock).
- `trade <id> <trader>`: a shopkeeper (npcs.toml `trader`). Your game opens the trade menu, and the server counts
  standing by that NPC as being at their stall for the `Shop` requests.
- `busy <id> <why>`: someone else is talking to it, or it's fighting.

The question keys send `ask <n>` (`dialogue::questions()`), and leaving sends `bye`. If the NPC stops on its own
(a fight starts, you walk off), you hear it through the `MenuClosed` event, as offline.

## Searching a body

A dead NPC's pack is opened like a chest (`Container`), with `b<its id>` in place of the chest's id. The server checks
the body is dead and within 24 voxels. It takes your arrangement only if no item was made or lost, as for chests. Your
game's copy of the NPC carries an empty pack that the server's word fills.

## The ATV

The ATV is the server's. It's summoned by the Spectral ATV spell, which the server casts. Your game's copy of a server's
world never summons, wrecks or rolls one on its own (`Simulation::atvMirror`). It takes every ATV from `Atvs`, and keeps
other people's moving at their last speed between messages.

`E` by one asks to get on (`Ride`). When the server's word says you're the rider, you're seated, and the riding
controls go up with your input (`Input` carries steer, lean, gas, hop and trick).

The ATV you ride is also stepped by your own game, so steering has no lag. When the server corrects your body
(`ClientWorld::onCorrection`), the ATV under you moves by as much. If it's ever more than 40 voxels out, it's put where
the server says. Others on an ATV are drawn seated, in its trick's pose.

## The Build tab

The Build tab works the same on a server: the cursor, snapping and previews use your game's copy of the plans
(`Plans`). Each edit (lay a foundation, a wall, a roof, a stair, paint, heights, remove, undo) becomes one line of text
(`game/PlanRequest.h`, the list is at its top). In your own world that line runs at once. On a server it goes as a
`Plan` request and the server runs the same line.

What gets built arrives as voxel edits, like anything else. Farms work the same way: plots are in the plans, crops
are voxels. Block numbers in the plans are translated through the `IdMap`, like every other block number.

`undo` takes back the last plan edit on the server, whoever made it.

## Admins: dev tools and the console

A server's admins are listed in `server.toml` (`admins = ["alice"]`). Its console's `op <name>` and `deop <name>`
change the list and save it.

An admin in Test Play can use the dev tools: fill, brush, copy and paste, the cube, explode and the rest. Their edits go
to the server as a `DevEdit`: the voxels with their blocks by name, 64 x 64 x 64 at most in one edit.

The game's console sends anything it doesn't run itself (`debug`, `where`, `outline`, `ping`) to the server. For
an admin the server runs:

- `give <item> [n]`
- `tp <x y z>`
- `heal`
- `mode <survival|test|spectator>`
- `time <hour>`
- `spawn <npc> [n]`
- `killall [radius]`
- `roaming [on|off]`
- `portal ...`
- `players`
- `help`

Anyone else is told they need to be an admin. The rest of the game's console (`fill`, `village`, `blueprint` and so
on) runs only in your own worlds. It lives in `game/Commands.cpp`, which is built with the game's graphics, so the
dedicated server doesn't have it.

## Fishing

The rod runs in the client, as in single player: the cast, the bobber, the bite's timing and the reel window need
the player's own input every frame. What it changes is the server's:

- **A catch** sends the catch (by its item and name in `fish.toml`), where the bobber is, its size and the water's
  kind. The server checks a rod is carried, the bobber is within the line's reach (`Rod::MAX_LINE`) and in water,
  that fish can live in that water, and that it's been 1.5 s since your last catch. Then it gives it: the fish into
  the pack, a chest's loot rolled on the server, a monster spawned out of the water. It also logs it in your journal.
- **A bite** uses a bait from the pack and wears the lure, on the server.
- **Fitting a lure** or **baiting the hook** (right click one in hand) is done by the server too.

The client is trusted with *which* fish bit, since it rolled it from the same `fish.toml`; the server refuses only what
can't be. That's enough for friends playing together. A stricter server would roll the catch itself.

## What works on a server

| Feature | On a server |
|---|---|
| Moving, combat, spells, dying and respawning | yes |
| Breaking, placing, doors, chopping, the hammer's pieces and blueprints | yes |
| Chests | yes (`Msg::Container`) |
| Eating, farm plots, resting at bonfires and beds | yes |
| Cooking, roasting, field crafting | yes (2026-12-17) |
| The fish market, the bank, traders | yes (2026-12-17) |
| Fishing, lures and bait, the fish journal | yes (2026-12-17) |
| The map, the journal and the character screen from the pause menu | yes (2026-12-17); a new look reaches the others |
| Portals, gates and instances | yes, through `RealmServer` (see [Dungeons](../world/dungeons.md)) |
| Talking to NPCs, trading with a shopkeeper, searching a body's pack | yes (2026-12-17) |
| The ATV: summoning, riding, tricks, others seen riding | yes (2026-12-17) |
| The hammer's Build tab (plans, farms) | yes (2026-12-17) |
| Meals on the HUD | yes (2026-12-17) |
| Dev tools and server commands from the game's console | for the server's admins (2026-12-17) |
| The game's other console commands (`fill`, `village`, `blueprint` …) | your own worlds only |

ROADMAP.md "Multiplayer" lists what's next.
