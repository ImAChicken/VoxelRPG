# Combat

Every body (the player, an enemy) fights the same way: a controller asks
through `HumanIntent`, physics runs the attack (`game/CombatMoves.h`) and the
hits are found for every body against every other (`game/CombatHits.h`).
What an attack does is data: a weapon item names a moveset
(`items.toml: moveset = "sword"`), and `data/registry/movesets.toml` fills its
slots (light chain, heavy, air light, air heavy, running heavies) with
attacks, each with its timing, damage, poise, reach, arc and pose. The long
comment at the top of `game/Combat.h` has the rest: poise, reactions,
parries, branching combos (`next_light`, `next_heavy`), charges.

## Focus

Added 2026-12-13 (Eddie: "Maybe we need the focus system on all our weapons.
Same with the charged weapon growing"). Tuning: `game/Combat.h` `FOCUS_*`.

| | |
|---|---|
| The meter | a player's `Human::focus`, 0 to 3 pips, shown beside the stamina bar (`ui/HudScreen.h drawFocus`): full pips gold, the next one filling |
| Building it | a light (or air light) that lands: a third of a pip. A heavy that lands without spending any: a little. A perfect dodge: a whole pip. Blocked or parried hits build nothing |
| Spending it | any weapon's heavy (the running heavies and every `next_heavy` too) spends every whole pip as it starts. Not a bow's draw, not NPCs (they don't build it) |
| What a pip does | +45% damage, +50% poise damage, +20% knock, longer hit-stop, and hyper armour from the heavy's start |
| The weapon grows | each pip spent grows the weapon along its length by half (three pips: 2.5×), and a full charge by 40% more. It grows through the wind-up, holds through the hit and draws back in the recovery (`AttackState::grow`). Its hit boxes grow with it (`hitshape::weaponBoxes`), so its reach does; fists and other no-model hits reach further by the same |
| Unspent | it holds 12 s after it last grew, then drains |
| Network | the server judges hits, so focus is built there; the snapshot carries it to its player (their HUD) and carries the pips a swing spent to everyone (their weapon grows on every screen) |

Console: `focus [pips]` sets it (no number: full); `stance [0|1]` draws or
sheathes the weapon (for test scripts).

## Mana

Added 2026-12-13 (Eddie: "We also should add a mana bar besides the stamina.
Spells should [expend] mana by default. Mana should recover at about 1 per
second by default. Very slowly. The energy drink should also restore mana").

| | |
|---|---|
| The meter | `Human::mana`, 100 (`combat::MAX_MANA`), the blue bar over the stamina bar (`ui/HudScreen.h drawMana`); saved with the player |
| Spells cost it | `spells.toml cost = { mana = … }` (an old `stamina` alone is read as mana; a spell can still give a `stamina` cost too). A channel's or aura's `drain` is mana a second. Not enough: no cast, and the bar flashes red |
| Coming back | `Human::manaRegen`, 1 a second (`combat::MANA_REGEN`): very slowly |
| Getting it back | an Energy Drink: half of it (`items.toml drink = { mana = 0.5 }`); the `heal` command |
| NPCs | cast free (their channels drain their stamina, as before) |
| Network | the snapshot carries it to its player (Protocol 13) |

## The martial staff

The quarterstaff item, shown as the Martial Staff (moveset `martial_staff`,
attacks `ms_*`), in the style of Black Myth: Wukong's staff:

| Attack | |
|---|---|
| Staff Strike, Backswing, Low Strike, Whirl, Heaven Sweep | the five-strike light chain; the Whirl hits twice, the Sweep stumbles them. Each builds focus |
| Smash | the heavy, from standing or any strike: the Smash stance. Raised high and brought straight down; hold to charge; it spends the focus the strikes built, the staff growing with every pip |
| Vaulting Strike, Leaping Smash | running, tap or hold heavy |
| Air Strike, plunge | in the air |

Only the Smash stance for now; Wukong's Pillar and Thrust stances, the staff
spin and spells for staves are in ROADMAP.md.

## Monster moves: swings, gap closers, packs and runes

A monster with its own model (no weapon of ours) fights with `swings` in
npcs.toml (`Simulation::swingTick`): a clip, when in it the blow lands
(`hit_at`), its reach and arc. Each swing can also say:

| Field | |
|---|---|
| `range = [min, max]` | how far the target may be for this swing to be picked (default `[0, reach]`). A swing whose min is over 0 is a **gap closer**: picked from out of reach (npc/States.h `gapCloser`): while running in (decided once an approach, `GAP_CLOSER_CHANCE`) or on its turn |
| `leap = { at, speed, lift, aim }` | at `at` s into the clip it springs `speed` vox/s along the way it faces (under 0: back) and `lift` up (gravity 40: lift 18 peaks about 4 vox). `aim` (default on for a forward leap): no faster than lands it half its reach short of the target |
| `hit_at = -1` | no blow at all: a move (the hop back) |

The wolves: a snap, a lunging bite (`leap` with no lift), the **pounce**
(Gallop_Jump from 18 to 34 away, aimed to land a bite short of you, knocks
you down: step aside as it springs), and a **hop back** (up close, back out
to circle again). The Bladefang adds a **dash cut** (`aim = false`: it
carries on past you, cutting as it goes).

**Packs**: `spawn_pack = { size = [min, max], with = { … }, rest = { … } }` on
a type: the `spawnpack <type>` console command (NpcManager::spawnPack) makes
every one `with` names (the one it has fewest of leads, in the middle), then up
to the size picked by weight from `rest`, spread round, all with one home. A
wolf pack: 3 wolves and a Bladefang, then 1 to 3 rune wolves of any kind.
`spawn` makes one at a time.
Roaming groups (roaming.toml) still make their own packs.

**Rune casters**: `body.rune` (fire, frost, storm, nature: `RUNE_NAMES`) and
`rune_color` pick the glyph on a rune model's forehead (made with
`tools/import_monster.py --runes`: every glyph is in the mesh, tagged in
each vertex's spare byte, and the shader hides the rest). It glows in that
colour, and as the monster casts (its `casts`, or a swing with a `spell`)
its eyes light up in it, fading after (`Npc::eyeGlow`, main.cpp). Settings >
Characters > Rune glow: Plain paints the rune on and leaves the eyes alone.
The four rune wolves: Emberfang (firebolts), Frostfang (ice spikes, a frost
nova up close), Stormfang (spark fans), Mossfang (spore clouds, bark skin).
