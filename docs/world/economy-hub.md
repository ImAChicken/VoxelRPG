# The economy hub

The Caribbean island ([Caribbean Village](caribbean.md)) is the game's trading
town: one island, kept for good behind the starter gate, with a shop in each of
its buildings. Eddie, 2026-12-20: "I'm thinking about making this our main
economy hub." Eight attendants staff the main resort. Use the counter or bank chest directly. Service stays available when a worker steps away. The planned move to NPC menus has no effect on current transactions.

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
| The Soup Pot | Soup | raw vegetables, seaweed, sardines and perch, beer, broth | meals and drinks |
| Hula Bar | Bar | beer, soda, energy drinks | nothing |
| Boat Repairs (on the dock) | Smith | weapons, shields, leather and iron armour | weapons, worn gear, shields, loot (pelts, bones) |
| Ice Cream Stand | Spells | thirteen spellbooks | spellbooks |
| Ocean View Inn | the bank chest | (your bank) | |

### The Soup Pot

![The Soup Pot, with its cook and its pot](images/soup-pot.jpg)

Eddie, 2026-12-21: "We should have a shop in the Caribbean island with a cooking pot." It's an open cook-shack in the first row, east
of the General Store. The pot at the front is a real one: interact with it to [cook](../engine/cooking.md), any time
of day. The counter behind it sells what goes in.

Its raw food is priced on purpose so that buying it, cooking it and selling the result (here or at the Mango Cafe) always loses a little.
Fish you catch and crops you grow are what make cooking pay. `hub_test` checks every pot recipe against every shop's prices,
so a new recipe or a price change that breaks this fails the test.

It's a lot of its own, so an island made before it gets it the next time you're near.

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
existed keeps its empty buildings (a whole new building, like The Soup Pot, does appear): `portal reset caribbean` (or a new Caribbean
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

## Caribbean attendants

| Building | Structure | NPC | Appearance |
| --- | --- | --- | --- |
| General Store | shop_counter_general | Nia, vendor_general | coast_merchant |
| Fish Market | shop_counter_tackle | Maris, vendor_tackle | coast_reef_guide |
| Mango Cafe | shop_counter_cafe | Rosa, vendor_cafe | coast_cook |
| The Soup Pot | shop_counter_soup | Briar, vendor_soup | coast_forager |
| Hula Bar | shop_counter_bar | Dante, vendor_bar | coast_bartender |
| Boat Repairs | shop_counter_smith | Teo, vendor_smith | coast_dockwright |
| Ice Cream Stand | shop_counter_spells | Luna, vendor_spells | coast_bookseller |
| Ocean View Inn | bank_chest | Inez, vendor_bank | coast_innkeeper |

Each attendant uses a fixed creator preset. See the Caribbean samples in docs/engine/avatars.md for outfit details. Ordinary villagers choose among four avatar bases using their appearance seed. Reloading resolves the NPC type and look again. Keep station services independent of the appearance.

The ice cream building still sells spellbooks. The old trade_chest, standalone fish_market, and Vertical Slice fisherman are separate services. The smaller layout can have a second bar. Staff belong to generated fittings. Placing a counter with the hammer does not create a resident.

GameSession::tickVillages queues placed fitting IDs and waits for loaded ground. A worker stands behind the counter or beside it when the older floor plan is tight. The role comes from the station's trader key or bank service. NPC types in npcs.toml have no trader field so talking to them cannot open a second shop. No stock simulation, ownership, business hours, wages or housing requirement applies.

On load, GameSession checks fitted structures supported by completed generated lots. NpcManager restores saved identities. A matching role with a home near that station counts as staffed, including workers away from home. This is a spatial match, not a saved contract. Missing workers can be replaced on reload. A blocked post is skipped until the next load. Removing or moving a counter does not retire its worker. Old islands without fittings remain unstaffed.

### Staff routines

Each shift uses local world hours. Workers start travelling at the boundary. Counters and banking stay available during the commute, visits and sleep.

| Worker | Wake | Shift | Sleep | Before and after work |
| --- | --- | --- | --- | --- |
| Nia | 06 | 08–18 | 22 | Cafe, beach |
| Maris | 04 | 05–15 | 20 | Pier, beach |
| Rosa | 05 | 06–16 | 21 | Fish market, bar |
| Briar | 07 | 09–20 | 23 | Fish market, tables |
| Dante | 11 | 16–02 | 03 | Beach, tables |
| Teo | 06 | 07–17 | 22 | Pier, bar |
| Luna | 08 | 10–20 | 00 | Bench, pavilion |
| Inez | 06 | 08–20 | 22 | Tables, bench |

To add another worker, give the NPC the routine state and add a [[shift]] table in data/registry/villagers.toml. Set type, title, activity (a loaded animation clip), wake, start, finish, sleep and two destination structure names in before and after. Use integer hours 0–23 in that order around the clock. F6 reloads shift hours and activities. Saved room assignments and visit points remain in place. Add matching about and people entries to dialogue.toml. Roles without a profile retain the original village schedule when given VillageLife.

StationLife.h binds a worker to a free ground-floor room and two outdoor visit spots. A missing visit falls back to home. Workers can face nearby neighbors when out. The local client plays occasional existing interaction or conversation clips. These are cosmetic gestures without held props, inventory transfers or persistent relationships. Doors, sleeping, danger responses and walking use the regular Routine state. Full, Lite and Frozen distance limits still apply.

The station stays in Npc::home for staffing checks. VillageLife saves apartment, workplace, doors and routes separately in npcs.dat. Existing standing attendants can take an assignment on load. Saved places persist when shift hours change. Rebuilding a street or changing destination tags does not rewrite saved routes. The smaller layout has no staff apartments and keeps standing attendants.

For another town, supply its housing type, room geometry and road planner at assignment. The resort adapter assumes south-facing doors and a flat promenade. Keep each route leg within nav::MAX_RANGE and each saved approach within 16 points. Update resortRoads with CaribbeanGenerator::promenade and dock when changing the layout. Test travel with simulation steps as well as checking empty door openings.

### Reuse from the village audit

The original villagers::populate fills beds and assigns smith, priest, storekeeper and carpenter jobs by blueprint tags. Its routines use homes, doorways, roads and a square. The Caribbean branch runs separately. It reuses standability checks, NPC saves and the existing Full, Lite and Frozen simulation tiers.

For a future NPC menu, use the fishing shack's fisherman as the trading example. NpcTypes reads trader per type. ServerHost handles talk and checks trade requests against a matching station within 14 voxels or a living matching trader within 18. ShopRequest addresses a catalog. Banking is a separate request and needs an explicit NPC path. Keep direct station access until that transition is requested.

### Regression checks

Run hub_test for seed 7 placements, one worker per main resort service, direct station range, door swings, walkable routes and stable UUIDs after save and reopen. Run villager_test for bed-based routines and npc_test for general NPC persistence. Exercise a multiplayer client separately when changing menu behavior.
