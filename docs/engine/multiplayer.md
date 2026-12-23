# Multiplayer: what runs where

Playing on a server (the dedicated `VoxelRPG-Server`, or a friend's game that is hosting) splits the game in two:
**the server owns the world and every player's things**, and each player's game (the client) shows it, predicts
its own movement, and asks the server for every change. This page says which side does what, how a change gets
made, and which features work on a server so far.

Code: `src/server/ServerHost.h` (the server's side of one world: clients, requests, snapshots), `src/server/RealmServer.h`
(several worlds and the portals between them), `src/client/ClientWorld.h` (the client's copy of a server's world),
`src/net/Protocol.h` (every message), `src/game/WorldActions.h` (`WorldRequest`, the one way the world changes).
Test: `net_test`, which runs a server and test clients in one program with no network.


## Open to LAN

(Eddie, 2026-12-23: "do we have a way to turn an active single player session into a lan multiplayer world?")

**Open to LAN** in the pause menu hosts the world you're playing. The world is saved and closed, `VoxelRPG-Server` is started on it in the background, and
your game joins it like anyone else's would, where you stood, as an admin. The pause menu then shows the address. Friends on your network
choose **World Generator → Join Server** and type it. They arrive by your world's spawn and walk through its gate to wherever you are.

**Close LAN** saves, puts everyone out and opens the world alone again, where you are. **Save and Quit** does the same and goes to the start menu.

| When | What happens |
|---|---|
| You're through a gate (Slice 3, the island) | you stay there, and closing puts you back in there |
| You're in a corrupted pocket, or a dev world | it can't be opened |
| The game is closed, or crashes | the server sees its input end, saves and stops. The next time that world's opened, your character gets what the server had (`lan.txt` in the world's folder marks it) |
| Port 27015 is taken | the next free one; the address shows it |
| The server can't start | the world opens alone again, and it says why |

The first time, Windows asks whether `VoxelRPG-Server` may use the network: friends can't join until it's allowed on private networks. Playing over the internet needs
port 27015 (UDP) forwarded to you, as with any server.

`server/LanHost.h` has the hand-over (GL-free): your place goes to the server as its own kind of player file and comes back as what single player
reads. `app/ChildProcess.h` runs the server, `net/LanAddress.h` finds the address. The server's side is `--lan <file> --admin <name>`: no server.toml, every checkpoint
committed. Its log is `logs/server.txt`. Test: `lan_test` (it runs the real server).

**Stopping it:** the game sends `stop` and closes the server's input. The server saves, removes the file that said it was up, and leaves at once (`std::_Exit`: an ordinary
exit on Linux can wait for ever for the thread that reads the console). If the file's gone and the program is still there 3 s later, the game ends it
(`LanHost::gone`): everything's saved by then.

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
| Your character, when you bring one (game/Characters.h) | you, at join; then the server | its lines in `Hello` (`character`), taken as they come; what the server sends back is saved into your character file ([Characters](characters.md)) |
| Walking in from another game's gate | you, as you cross; then the server | `Msg::WorldList` lists its worlds (a `Hello` with watch `@worlds`); a watch connection on the one picked; `Msg::Arrive` makes it your player connection, with your character and where you came out ([Characters](characters.md) "Through a gate, seamless"); home again the same way: your game alone opens the server's gate onto your own world, and leaves the server as you cross ("The way home, seamless") |
| The rod's cast, bite timing and reel window | client | what it lands goes to the server (see "Fishing") |
| Menus, the camera, sound, the MP3 player | client | not sent |

A client may **rearrange** its pack (drag items, pick what's in hand, set loadouts). That goes up as `Loadout`, and
the server takes it only if it holds exactly the same items (`proto::applyLoadout`). Anything that **adds or removes**
items must be a request instead, or the server refuses the arrangement and sends its own pack back. This is why
cooking or selling on a client used to look as if it worked and then undo itself.

## The ground

Both sides make the land from the same seed, so only the **columns that differ** from it are sent (`Modified` lists them, `ChunkData` is one whole, `Edits` are
single voxels after that). Each is sent **once** to a connection, when it's near what that connection looks at.

So the client must never lose one. A streamer that fills a server's world has `WorldStreamer::skipLoad` set (main.cpp `serversColumns`), and for those
columns it doesn't make them from the seed, doesn't unload them however far away you go, and throws away one it was already making when the server's word came. Any new
streamer on a server's world needs it: without it there's a hole in the ground where somebody built, or round a gate.

## Through a gate

Your game watches the world behind a gate over a second connection (`Hello`'s `watch`), so walking through only swaps the two (`Swap`). Whichever side sees you cross first
starts it:

| First | What happens |
|---|---|
| The server | `Swap` tells the game, which moves you and the camera |
| Your game (the usual one) | it's through at once and says so on the connection it leaves (`Crossed`, with its last input's number). The server uses the inputs up to that one, and its body crosses by itself. If it stopped short of the gate, or an input was lost, it's taken through (`RealmServer::finishCrossings`), as long as it's within 24 voxels of that gate |
| Your game, and the server never agrees | after 3 s it joins again where the server has you |

A connection that becomes yours goes on from 256 input numbers later (`proto::INPUT_JUMP`), so the server can tell late steps from your last visit from new ones.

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

The game's console sends anything it doesn't run itself (`debug`, `where`, `outline`, `particle`, `rumble`, `ping`)
to the server. For an admin the server runs its own commands:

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

and, after those, the rest of the game's console (`fill`, `village`, `blueprint`, `flatten`, `cleartrees` and so on:
`help <command>`). Those are the same commands as single player's (`game/Commands.cpp`, built into `voxelrpg_core` so
the dedicated server has them), run on the server's world (`ServerHost::gameCommand`) with the admin's own dev tools
there (their selection and clipboard, kept for them). Their edits reach everyone as any edit does. There's no
crosshair on the server, so a command takes coordinates (`~` is where you stand). Anyone else is told they need to be
an admin.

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

## Ground effects

Ground effects (the shockwaves, the lightning, [Ground effects](ground-effects.md)) are the server's: it leaves
them, they hit on the server, and their summons are its NPCs. The game's own copy of a server's world is a *mirror*
(`Simulation::mirror`, set in main.cpp beside `atvMirror`): nothing in it leaves a ground effect or calls up a
summons, even your own predicted swing. Instead:

- when one is left, the server sends `Msg::Ground` (`proto::GroundMsg`: by its ground_effects.toml id, never its
  number; whose, where, facing, delay, power, pips) to every client whose view reaches it. The game copies it in
  (`Simulation::mirrorGround`) and draws it by its age: the mark, the ring's dust. The copy never hits anything.
- when one goes off, a second `Msg::Ground` (how big, how many it hit) becomes the game's `GroundActed` event:
  the bolt, the shake, the sound.
- a summons comes with its summoner (`SpawnMsg::summoner`), so your Thunder Slam's wolves are on your side in
  your game too (lock-on, their bar); the server keeps their time.

Your own lightning shows a round trip after you press for it (the server's word), not at once.

## Spells and projectiles

Spells and projectiles are the server's too: it casts them, they hit there, and what they leave (ice, structures,
summons) is its. Others' bodies in your game are only copies, which never cast or shoot, so the server tells every
client in view, with `Msg::Spell` (`proto::SpellMsg`, by spells.toml id or the projectile's kind, never a number):

| What | When | The game does |
|---|---|---|
| `Cast` | a spell's delivery (`SpellWorld::spellCast`): from, its aim, where it went (a beam's end, an area's, wall's or rune's spot), its first bolt's id | draws a copy (`SpellSystem::show`): bolts that fly, a beam; they reach nobody. Areas, walls' strips and runes are ground effects (`spell:<id>`): their copies come as Msg::Ground, and a rune's goes when its "acted" comes |
| `Gone` | a bolt gone on the server (it hit, ran out: `spellGone`) | takes the copy with that id away, or (yours, flown ahead) the nearest of that spell |
| `Shot`, `ShotGone` | an arrow, an ice spike or a thrown can loosed and gone (`Simulation::Shown`, from the projectiles' list) | a copy that flies and is drawn (`Simulation::mirrorShot`), then taken away (`shotGone`) |
| `Fx` | every spell's flash (`SimEvent` Spell: its cast, a hit, a tick, an aura on or off) | the event that plays its particles and sound; an aura on someone else |

Your own casts are already in your game (predicted), so their `Cast` and `Shot` are skipped, except a trigger's
(`child`: an `on_hit` burst). In the mirror (`SpellSystem::mirror`) your bolts still fly, but set off no triggers
and place nothing: the server's come in. Every flash is the server's, so even your own sparks come a round trip
late. The server sends these only when `Simulation::showFeed` is on (`ServerHost` sets it).

A monster's swings (`npcs.toml swings`, `Simulation::swingTick`) and a hopper's lunge go in the snapshot
(`BodyState` `F_MON_SWING` with the swing and its time, `F_LUNGE`), and a cast is marked `F_CAST`, so its clips
play in every game, not only the server's.

## The golden pole

The corruption ([The golden pole](../world/corruption.md)) runs on the server. Touching the pole in your game sends
`Msg::Gate` `"pole x y z"`. The server checks you're by a pole there, then makes the pocket and starts the spread
(`PortalDirector::touchPole`, the same code as single player). The world it's in copies its chunks as it does in
single player. Its state goes to every client in that world with the realm's text (`"corrupt"` lines: corruption.dat's,
the clock to the half second; main.cpp `readRemoteCorruption`). Your game draws the red, the ring and the wall from
it, and runs the clock between the server's words.

`RealmServer::tickCorruptions` moves you across. Inside a complete circle (after its 1.6 s rise), once the pocket's
ground under you is loaded, your body goes to the pocket where you stand. Near the circle your game watches the
pocket (a watch connection, like a portal's far side), so the server swaps the two connections and nothing loads.
In the pocket, falling far below where you last stood kills you. Dying offers just outside the circle in the world
it came from (`respawnOptions`, `corruption::wayOut`). When the boss falls the pocket's clock runs out
(`instanceFinished`), and `evacuate` puts everyone back in that world where they stand, the pole spent.

## What works on a server

| Feature | On a server |
|---|---|
| Moving, combat, spells, dying and respawning | yes; others' spells, arrows and monsters' swings drawn for you (2026-12-18: `Msg::Spell`) |
| Ground effects: shockwaves, lightning, the summons they call | yes (2026-12-18: `Msg::Ground`) |
| Breaking, placing, doors, chopping, the hammer's pieces and blueprints | yes |
| Chests | yes (`Msg::Container`) |
| Eating, farm plots, resting at bonfires and beds | yes |
| Cooking, roasting, field crafting | yes (2026-12-17) |
| The fish market, the bank, traders | yes (2026-12-17) |
| Fishing, lures and bait, the fish journal | yes (2026-12-17) |
| The map, the journal and the character screen from the pause menu | yes (2026-12-17); a new look reaches the others |
| Portals, gates and instances | yes, through `RealmServer` (see [Dungeons](../world/dungeons.md)) |
| The golden pole: the spread, the pocket world, its boss, back home | yes (2026-12-18) |
| The fountain's far island: its door, portal, stones, falls and prize | yes (2026-12-20) |
| The fountain's sky rooms and duel: the second and third doors, the waves, the portals on, the prize (`GameSession::tickArena` on the server; what it says goes out as notices) | yes (2026-12-21) |
| Dropped items: seen by everyone, taken by whoever gets there first ([Dropped items](dropped-items.md)) | yes (2026-12-20); felled logs still aren't |
| Dropping from your pack, eating from the inventory (Op::Drop, Op::Eat) | yes (2026-12-20): the server does it |
| Talking to NPCs, trading with a shopkeeper, searching a body's pack | yes (2026-12-17) |
| The ATV: summoning, riding, tricks, others seen riding | yes (2026-12-17) |
| The hammer's Build tab (plans, farms) | yes (2026-12-17) |
| Meals on the HUD | yes (2026-12-17) |
| Dev tools and server commands from the game's console | for the server's admins (2026-12-17) |
| The game's other console commands (`fill`, `village`, `blueprint` …) | for the server's admins (2026-12-18) |

ROADMAP.md "Multiplayer" lists what's next.
