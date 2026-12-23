# Characters

A character is kept apart from any world, as in Terraria. Its pack, worn gear, loadouts, bank, fish journal,
meals, look and dev inventory go with it wherever it goes: its own island, the worlds its gates open onto, servers.
A world keeps only where each character is in it. Eddie, 2026-12-20: "I want this to be a bit like terraria. Where
the character is saved independent of world."

Who plays which world (Eddie: "The selected character should always load into it's starter Island world. The other
worlds should use the world specific character unless we use a dev tool to select a different character"):

- **Choose Character** wakes the one you click by a bonfire in the world they were last in (below), and from there through
  its gates.
- **A World Generator world** (New World, Load World) is played by **its own player**, kept in the world's
  `player.dat` as before; old worlds' players are as they were. A new world's player gets its world type's kit.
  With **Play as** set to one of your characters, that one goes in instead, and the world's own is left as it was.
- **The console's `character <name>`** (dev) plays one of your characters in the world you're in instead: the
  world is saved and opened again with them, at that character's place in it (its spawn the first time).
  `character world` goes back to the world's own player, `character list` names them all.

Code: `src/game/Characters.h` (the files), `src/ui/MainMenuScreen.h/.cpp` (the menu), `src/main.cpp`
(`playCharacter`, `saveCharacter`, the loading part of `enterWorld`). Kits: `src/game/Kits.h`, `data/registry/kits.toml`.

## The start menu

![The menu over the last world, choosing somebody else, and making somebody new](images/start-menu.jpg)

(Eddie, 2026-12-23: "There should be 3 options on the menu, choose character, world generator, and quit.")

- **Choose Character**: the one you last played at the top, **New Character** under it, then the rest, the latest first. A click
  plays that one, by the bonfire they wake at. **Delete** asks again first. A deleted character's home island stays in `saves/` (make one of the
  same name and it's that island again).
- **World Generator**: **New World**, **Load World** and **Join Server**, and **Play as**: the world's own character, or one of yours. It goes for all
  three, and can be changed on the Join page too.
- **Quit**.

Esc (or the controller's B) goes back a page; on the start menu itself Esc closes the game.

**New Character** opens the character creator, before there's any world. Its first tab is **Name**; the others are the ones the pause menu's creator has. **Suggest**
gives a name nobody has (a controller can't type one). Nothing is saved until **Create**, which wants a name first. Then they arrive on their island.

### The world behind it

(Eddie, 2026-12-23: "the last characters last opened world should be opened behind the start menu. Either sitting at the last bonfire in that world, or
the first bonfire if they have never accessed one.")

The picture behind the menu is the game itself, already open on your last character, sitting by a fire. Choosing them takes the menu away: they get up
and the camera comes round behind them, with no loading. The cursor on another character shows that one there instead. Playing them opens
their own world behind their name. **New Character** opens the creator in the scene, on the body standing there.

**Where a character wakes** (`game/Wake.h`):

| They were in | They wake |
|---|---|
| a world with bonfires (their island, the Caribbean, a slice, the valley, the Mushroom Islands) | at the one they last rested at there (`respawn_fire`, one for each world), else its first |
| a corrupted pocket, a dungeon: no bonfire | in the world it was opened from |
| a trip that's closed since | in the main world: their island |
| a server, or a World Generator world with no bonfire | on their island |
| a World Generator world with bonfires (Play as) | there |

It's always mid-morning on the island and the Caribbean. Those two go on living behind the menu. Anywhere else everyone holds still, so nobody's
fought from a menu. The Caribbean's bonfire is on the beach (`CaribbeanGenerator::bonfireAt`), put in worlds from before it had one too.

**Nobody yet.** The first time, a new Starter island is made behind the menu, with a character of no name. Whoever's made there has that island
(`home.txt` in their folder names it), so they step straight into it.

**When a save won't open.** One that can't be read is left alone and says so, and a new island is there instead. If the game goes down while it's opening one at
the start (`saves/opening.txt` is still there), the next start doesn't try that one by itself.

**Settings > Game > Start menu** turns the scene off (Plain): it starts about 2 seconds sooner, and every character loads as they're chosen.

In main.cpp: `Title`, `openTitle`, `titleFrame`, `titlePlay`, `openCreator`, `closeCreator`. Every way out of the scene closes its world with
`closeTitle`. Test scripts go without it unless `VOXELRPG_SCENE=1`. Test: `wake_test`.

### The character's Join page

(Eddie, 2026-12-20: "The join server tab should allow a connection to a new server or open your home worlds as well.")
**Join Server** with one of your characters under **Play as**. The page has three parts:

- **An address** box and **Its worlds**. The server is asked which worlds it has (as at a gate: `Msg::WorldList`).
- **Servers you've been to** (`saves/servers.txt`, the last used first, up to 8: game/ServerWorlds.h `known` /
  `remember`). Clicking one lists its worlds.
- **The server's worlds**, the busiest first. **Join here** joins that world as the character. Behind a loading
  screen the game watches the world round its gate, then arrives out of the gate (`joinServer`'s `world`: a watch
  connection, then `Msg::Arrive`). On the server, the way home is open from its gates as below.
- **Its home worlds**: its island and the instances its realm has open (the Caribbean island, a crypt with its
  clock). **Play here** opens the island, then fades through to the instance.

With **The server's own** it asks for an address and a name: the server's own player of that name.

## The files

```
saves/characters/<name>/character.dat   the character: everything Player::write writes, less where it stands
saves/<world>/players/<name>.dat        where that character is in that world (and its realm's instances)
saves/home-<name>/                      its own Starter fish island, an ordinary world
saves/characters/<name>/home.txt        its island's name, when it isn't that one (made before they had a name)
saves/characters/<name>/last.txt        the world they were last in
```

`characters::split` sorts a player's lines. Its place in a world is the keys `pos`, `facing`, `mode`, `spawn`,
`respawn_*`, `look` and `away`; everything else is the character's. A world's own place file goes in the realm's
main world folder (an instance's player is the realm's, as before), with `away=1` inside an instance. A world's own
player (no character) is still the whole of `player.dat`, never mixed with a character's files.

A new character's file has `kit_pending=<kit>` (files from before 2026-12-23 may have `new_character=1`: ignored). The first time it
arrives anywhere it's given that kit and the dev kit, and the file is saved at once without those lines, so a kit is
never given twice.

## Safe islands

Playing a character, no enemies turn up on its Starter fish island or on the Caribbean (`GameSession::keepPeace`, each time one is opened).
A World Generator world keeps what its Enemies row says, a server what its owner set. The console's `roaming on` brings them back until the
island is next opened.

## Where a character's gates go

Eddie, 2026-12-23: "On the starter Island and character saves, we need access to the starter Island home, the Caribbean
island, and slice 3 as an instance, and the server connection." So the gate on a character's island, and the gates of the
worlds opened from it, list only those four. Home shows when you're away from it.

- Which places are listed is data: `character = true` in data/registry/portals.toml (F6 reloads it). `PortalDirector::offered`
  reads it, for the menu and for what a server lets a player open.
- A World Generator world's gate still lists every place. It's told apart by its name: a character's worlds start `home-`.
- A world of another kind that was already open stays on the list until its time runs out, so nobody loses the way back.
- The console's `portal open <id>` opens any of them anywhere, for testing.

Test: `character_test`.

## Kits

Every table in `kits.toml` with `items` is a kit, by its name. A kit can also `include` the `kit` command's lists:
`weapons` (one of everything that fights), `food` (the best four meals), `drinks`, or `combat` (food and drinks), six
of each unless `include_count` says otherwise (`Kits::packOf`, shared with the command). `[world]` picks the kit a new
character gets, by world type key, and `default` covers the rest. It's `starter`, apart from `flat`, which keeps the
building tools. Eddie: "We need a starter kit. All world types should use a starter kit from now on, but we should be
able to change kit by world type." A server gives its own new players `[world]`'s kit for its world type too, unless
its `server.toml` has a `starter_kit`.

### Where a kit's items go

(Claude, 2026-12-21; Eddie: "Mp3 should be in item slot 1. Fishing rod in 3, the rest in the inventory not hotbar",
the ATV spell "bound to dpad down in the quick slot".) An entry can be a table with:

| Key | What it does |
|---|---|
| `slot` | the hotbar key it goes in, 1-10 as the hotbar numbers them (1 and 2 are the left hand's) |
| `pack = true` | into the pack, past the hotbar |
| `quick` | the quick option it's bound to (held Start): `dpad_left`, `dpad_up`, `dpad_right`, `dpad_down`, `x`, `y`, `b`, `a`, or 1-8 |

A kit's `rest = "pack"` sends every entry without a `slot` to the pack. The first two weapons still equip as
loadouts 1 and 2, armour is worn, and drinks and spells still fill the combat X and Y buttons. The starter kit: the
MP3 player in slot 1, the rod in 3, the ATV spell on D-pad down, the sword, Flaming Fist, Martial Staff and iron
warhammer and the rest in the pack (the sword and fist equipped).

A slot that's already taken: its item stays, and the kit's goes in the pack instead (Eddie: "items should just go
other places in the inventory instead of assigned slots if they are taken"), unless the kit is given with `equip`.

### The kit command

`kit give <kit> [equip] [bank]` hands out any kit (`Kits::give`):

- **`equip`:** the kit's weapons and armour replace what's equipped, its quick options replace what's bound there,
  and its slots are taken (what was in one moves to the pack). Without it, only empty equip slots, quick options and
  hotbar slots are filled.
- **`bank`:** first, everything carried, equipped or not, goes into the player's bank (`Kits::bankAll`), and the
  combat buttons are cleared.
- With no kit, or one that isn't there, it lists the kits.

Test: `character_test` (the starter kit's places, banking, with and without `equip`, a taken slot).

## On a server

The character goes with you. `Hello` carries its lines (`proto::Hello::character`, protocol 23), and the server takes
them as they come (Eddie chose this over the server keeping its own copy). From its own player file it keeps only
where the player is in its world. While you're there, what the server sends back (`PlayerState`: pack, bank,
journal, meals) is what's saved into your character file: on every autosave, and when you leave or are dropped. The
dev inventory isn't a server's, so it's kept as it was.

- **Join Server** as **The server's own** is the server's own player of the name you type, as before.
- **Through a gate, seamless** (Eddie, 2026-12-20: "a 45 second connection into an option instance or persistent
  world on another server. They should have an option to select and worlds should be sorted by player count. For
  now, this portal should only work for the connecting player."):
  1. Any gate's menu has **Connect: a server (type its address)**, and **Connect: <address> (been there)** for each server
     you've been to (game/ServerWorlds.h). A short connection asks the server which worlds
     it has (a `Hello` with watch `@worlds`, answered by `Msg::WorldList`: `RealmServer::worldList`). It lists every
     open instance with a gate, every kept world (the Caribbean island), open or not, and the server's own main world
     when its gate is built ("<name> (main world)", out by the gate at its spawn), each with its player count.
  2. The gate's menu lists them, the busiest first. Pick one and the game opens a watch connection on that world,
     round its gate (a watch with no point: `ServerHost::gateAt`). A kept world nobody has opened yet opens then
     (`routeWatch`). The world is copied here (`Worlds::addRemote`, never stepped or saved here: `Entry::mirror`),
     streamed round its gate, and a portal of kind `server` joins your gate to that gate, so you see it through the arch.
  3. The way stays open **45 seconds** (`SERVER_WALK_SECONDS` in main.cpp), counted from when it opens. Ten seconds
     before it closes you're told; the gate's menu has **Close the way** to shut it early.
  4. Walk through: your worlds and character are saved and closed. The watch connection becomes your player
     connection (`Msg::Arrive`: your character's lines, your look, where you came out), and you go on walking on
     the server, with nothing loading. The server takes the character as it comes, as in a join.
  5. Only you can use it: the link is in your game alone. Your NPCs don't follow you through, and that server's
     players see its gate as it was.

  Console: `portal server <address>` (the list), `portal walk <n>` (open onto its world n), `portal walk close`.
- **The way home, seamless** (Eddie, 2026-12-20: "Seemless way home. Whether on a server or home, there needs to be
  a list of available worlds and instances per save."). On a server you came to with your character, its gates'
  menus list your home save's worlds too: **Home: your island**, and each of its open instances with a gate (**Home:
  your Caribbean Island**). They come from your realm.dat (main.cpp `homeRealm`, read as you arrive). Pick one and that
  world opens in your game. A portal of kind `home` joins the server's gate (in your copy of its world) to that world's
  gate, for 45 seconds, and **Close the way** shuts it early. Walk through and the server's connection closes, with
  the character saved as the server had it. Your body is in your own world, which plays as it did before you left,
  with nothing loading (main.cpp `crossHome`). Only your game has that link: the server's players see its gate as it was.
  With no gate at home to come out of, the menu has the old **Home: back through to your own world** instead (a
  loading screen to your main gate). Console: `portal home` (that old way), `portal home list`, `portal home <n>`
  (the seamless way to home world n). If the server refuses you as you arrive (full, or your name already
  playing there), you're sent home.

  ```mermaid
  sequenceDiagram
      participant G as Your game
      participant S as The other server
      G->>S: Hello (watch "@worlds")
      S-->>G: WorldList, then Refused "listed"
      Note over G: the gate's menu: its worlds, busiest first
      G->>S: Hello (watch "<world> 0 0 0")
      S-->>G: Welcome (the world), its chunks, RealmState (its gate)
      Note over G: drawn through your gate, 45 s
      G->>S: Arrive (character, look, where)
      S-->>G: Welcome (you), snapshots: you play there
  ```

  An older save's gate may still hold an address from before (`Realm::servers`, `server <world> <address>` in realm.dat).
  Walking through that gate joins the server behind a loading screen, as it did before. Opening a seamless way from that
  gate drops the old address.

Anyone can edit their character file and bring anything to a server that takes characters as they come. That's fine
among friends, but not for a public server; a server setting to keep its own copy is the way to close it.
