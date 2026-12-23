# Death and respawning

Decided by Eddie on 2026-12-16:

- Dying costs nothing yet: nothing is dropped.
- For **30 seconds** after dying, a heal can bring the body back up where it lies.
- After the 30 seconds the body **can't be revived**, but nothing forces a respawn: the player stays down until they pick where to come back.
- The player can pick at any time, which is the "respawn now" option.

Code: `src/game/Respawn.h` (the rules and the records), `sim/Simulation` (the countdown, reviving, `respawn()`),
`main.cpp` (the death menu, single player), `server/ServerHost.h` and `server/RealmServer.h` (servers). Tests:
`respawn_test`, plus the "dying" parts of `net_test` and `sim_test`.

## Where you can come back

| Spot | What it is | When it's offered |
|---|---|---|
| **The portal** | where you last came out of a portal (a gate, a dungeon's portal room), or the portal you last used; crossing into or out of an instance with portals.toml `respawn_portal = false` (the corrupted pocket) doesn't count | always; if you've never come through one, or its world is gone, it's the world's own spawn instead ("Respawn at the world's spawn") |
| **The bonfire** | where you last rested at a bonfire (hold E by it) | once you've rested at one, **in any world**, unless that world was an instance that has since closed |
| **The bed** | where you last slept in a bed (E on it) | the same: once you have, in any world, unless its instance has closed (Eddie: "Beds should be a third option") |

Each rest sets only its own kind: sleeping in a bed keeps your bonfire, and the other way round. So someone who came
through a portal and hasn't rested anywhere only gets the portal; someone who has done both gets all three. Someone who rested at the
starter island's bonfire and then went into a dungeon can pick either: the dungeon's portal room, or the bonfire back
home (a trip through the fade, as if through the gate). The menu names the world when it isn't the one you're in:
"Respawn at the bonfire (home)", "… (Undead Crypt)".

Each world's last bonfire is kept too (`respawn_fire`, a line each): it's where the [start menu](characters.md#the-world-behind-it) finds them.

The spots are saved in the player's file (`respawn_bonfire=x y z <world>`, `respawn_bed=…`, `respawn_portal=…`; the world is
the realm's name for it: `<main>` or `<main>/instances/<id>`). A player saved while dead loads already past
the revive window, so they see the menu.

## Being revived

`respawn::REVIVE_WINDOW` (30 s). While a player is down for less than that, `Human::canRevive()` is true and:

- **heal spells reach them** (`SpellSystem::reaches`, `apply`): a spell that heals allies or everyone, cast by
  another player. Damage, statuses and everything else still skip a body. A heal that only targets its caster
  (Mending Light) can't revive anyone;
- **Rekindle** (`spells.toml`, its book `book_rekindle`, in the Starter Island and player kits for new characters,
  and on the dev menu's Spellbooks page) is the one made for it: a heal of 40 round
  the caster, 18 voxels across, for allies, with a 20 s cooldown;
- when health goes above 0 the Simulation stands them back up where they lie (the ragdoll gets up as it does after a
  knockdown) and sends `SimEvent::Revived` ("You're back on your feet.").

Falling into the void (Mushroom Islands) is death past reviving straight away: there's no body to heal.

## The death menu

The death menu uses the talk box, titled "Respawn", under the red YOU DIED. Its line counts the revive window down
("A heal can still bring you back: 18 s"), then reads "Too late to be revived. Pick where to come back." Pick an
option with ↑/↓ and Enter, or E (on a controller: the D-pad and A).

- **Single player:** the menu is built from `deathOptions()` in `main.cpp`. A spot in the world you're in:
  `Simulation::respawn(player, at)`. A spot in another world: you're made whole, then a gate trip
  (`PortalDirector::goHome` or `resume`, arriving at the spot: `Travel::toSaved`).
- **On a server:** the server works out the options and sends them when you die (`Msg::Respawn`: `option <portal|bonfire|bed>
  <label>` lines and `dead <s>`). Your pick goes back as `portal`, `bonfire` or `bed`.
  - A spot in your world: `respawn()` there.
  - A spot in another of the realm's worlds: the body is moved there (`Worlds::transfer`, opening the world if it
    was asleep), respawned, and your client joins that world again, as through a gate (`RealmServer::respawnAt`).
  - Resting at a bonfire or a bed on a server is a request (`WorldRequest::Op::Rest`, the structure's id): the server
    checks you're by it, heals you and keeps the spot (the bed's or the bonfire's, by its tag).
  - Coming through a portal on a server sets the portal spot (`RealmServer::moved`).

## Not yet

- Losing anything on death (Eddie: "we don't want to drop items yet").
- Clicking the menu's options with the mouse (keys and the controller only, as at a gate).
- Other ways to revive: items, a "help up" interaction, NPC healers.
