# The economy hub

The Caribbean island ([Caribbean Village](caribbean.md)) is the game's trading
town: one island, kept for good behind the starter gate, with a shop in each of
its buildings. Eddie, 2026-12-20: "I'm thinking about making this our main
economy hub." There are no shopkeepers yet ("No npcs yet just interactable blocks
for menus"): each shop is a counter you use with the interact key.

## Getting there

A world made with a portal (New World > Portal: At spawn) has a gate by its
spawn. Its menu lists **Caribbean Island (kept)**. Open it and walk through. Any
other world's gate can be connected to the island too: the Vertical Slice's gate
menu offers it (gates connect to any world:
[portals](dungeons.md#portals)).

Most portal destinations are temporary: each trip makes a new world that is
deleted when its time runs out or the gate closes (see
[portals and instances](dungeons.md#instance-dungeons)). The island is a
**kept world** instead:

- It has no clock. It never warns you or closes by itself.
- It lives in one folder, `saves/<world>/instances/caribbean/`, made the first
  time the gate opens onto it.
- Disconnecting a gate from it leaves it open. Closing it only puts it away.
  The world is saved, and opening the gate onto it again brings you back to the
  same island with everything you built or left there.
- A trip or pocket opened from inside it is still temporary, and goes when its
  gate closes.

Any `[[dungeon]]` in `data/registry/portals.toml` can be kept with
`persistent = true`; its `minutes` is then ignored.

### Making it again

The game saves every chunk you have been to, so a change to the island's
generator only shows in land you haven't visited. While the generator is still
being worked on, wipe the island and let the next trip grow it fresh:

```
portal reset caribbean
```

It refuses while you're on the island (go home first). On a server, an admin
runs the same command; anyone on the island is moved out first. It deletes the
island's folder, so everything built there goes too.

## The shops

| Building | Counter | Sells | Buys |
|---|---|---|---|
| General Store | General | bread, seeds, the hoe and watering can, iron tools, the travel pack, the MP3 player | anything with a price, for half |
| Fish Market | Tackle | rods, bait, lures, the grappling hook | fish, roasted fish, junk |
| Mango Cafe | Cafe | meals: bread, pies, soups, stews, roasted fish | crops, seeds, meals and drinks |
| Hula Bar | Bar | beer, soda, energy drinks | nothing |
| Boat Repairs (on the dock) | Smith | weapons, shields, leather and iron armour | weapons, worn gear, shields, loot (pelts, bones) |
| Ice Cream Stand | Spells | thirteen spellbooks | spellbooks |
| Ocean View Inn | the bank chest | (your bank) | |

Prices are fixed: an item's `value` (items.toml) times the trader's `markup`
to buy, times `pays` to sell. A specialist pays the full value for its own
trade's goods; the general store takes anything but pays half, so where you sell
matters. Rewards stay rewards: the boss weapons, the Mushroom King's book and the
far island's course prizes aren't in any stock. `hub_test` checks that.

The shops' stock and what they buy are `[[trader]]` entries in
`data/registry/traders.toml` (F6 reloads them). `buys` is one word or a list:

| Word | What it takes |
|---|---|
| `fish` | fish, roasted fish and junk from fishing |
| `weapons` | anything you fight with (not tools, spellbooks or shields) |
| `gear` | worn gear and shields |
| `spellbooks` | spellbooks |
| `food` | meals and drinks (raw fish is `fish`) |
| `crops` | seeds and what they grow |
| `tools` | tools |
| `loot` | anything else enemies drop (pelts, bones, charms) |
| `catch` | the first traders' rule: nearly anything with a price |
| `all` | anything with a price |
| `none` | nothing |

The rule for each word is `trade::Trader::kindOf` in `game/Trade.h`.

## Counters

A counter is a station piece, `shop_counter_<trader>` in
`data/registry/structures.toml`: one entry with `materials`, so each shop's
counter is its own type with its own colour and `trader = "{m}"` naming the
trader by the material's key. Interact with one to open that trader's trade
menu (`ui/TradeScreen.h`; on a server the purchase is a `Shop` request:
[multiplayer](../engine/multiplayer.md)). They're on the hammer's menu too, so
you can set up a shop anywhere.

A new shop is a `[[trader]]` plus a key in the counter's `materials`
(`smith = "chest_iron"`: the trader's id and the counter's colour).

## Fittings: what goes inside a building

The counters are put inside the island's buildings by their `fittings` in
structures.toml:

```toml
fittings = [ { piece = "shop_counter_general", at = [12, 1, 6] } ]
```

`at` is the piece's low corner, in voxels from the building's origin; `rot`
turns it by quarter turns. When the world builds the building
(`GameSession::tickVillages`, for each generated lot), it places every fitting
after the shell, held up by the shell. A fitting that doesn't fit is skipped and
logged. A building placed by hand with the hammer is the bare shell.

Fittings are placed when a lot is first built. An island made before the shops
existed keeps its empty buildings: `portal reset caribbean` (or a new Caribbean
world) builds them with their counters.

## In the code

- `world/Realm.h`: `DungeonKind::persistent`, `Realm::create` (a kept world's one
  folder), `tick` / `beaten` (no clock), `remove(..., wipe)`, `reset`, `kept`,
  `leftText`.
- `game/Portals.h` / `.cpp`: the gate's menu lines; `PortalDirector::resetKept`.
  `main.cpp` and `server/RealmServer.h` save a kept world when it closes
  (`beforeRemove`) and run `portal reset`.
- `game/Trade.h`: `Trader::buys` and `kindOf`.
- `game/StructureRegistry.h`: `StructureType::fittings`; the trader's `{m}`.
- `server/GameSession.cpp` `tickVillages`: places the fittings.
- Test: `hub_test` (what each shop buys, the counters inside a new island's
  buildings, the kept world opened, closed, reopened and reset).
