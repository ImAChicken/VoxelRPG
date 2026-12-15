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

## Air attacks

Every melee weapon has an air set (movesets.toml `air_light`, `air_heavy`):
an air light (light in the air: a lurch up; light again, where it has one,
the second), and heavy its plunge: it hangs (`PLUNGE_HANG`), drops, and slams
all round on landing (knockdown). Every plunge plays Sword_GroundPound
(anim_map.toml `sword_plunge`: the weapon held raised while it falls), the
air lights Sword_Aerial_A and _B. A plunge spends focus like a heavy.

| Weapon | Air lights | Plunge |
|---|---|---|
| Sword | Air Slash, Air Cross | Plunge |
| Martial staff | Air Strike, Return Strike | Pillar Drop (grows with focus) |
| Warhammer | Air Swing, Backswing | Meteor Hammer (guard crush) |
| Greatsword | Air Cleave, Return Cleave | Earthsplitter |
| Axe | Air Chop | Splitting Drop |
| Club | Air Clout | Crashing Drop |
| Spear | Air Sweep | Skewer Drop (reaches far) |
| Dagger | Air Slice, Air Flick | Drop Stab |
| Fist | Air Jab, Air Cross | Meteor Drop |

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

**Hunting** (style `"hunt"`, the wolves): the encounter (npc/Encounters.h
`huntSpot`) gives each hunter a place on a ring round its prey, `hold_dist`
out, spaced evenly and turning (`hunt_orbit` rad/s, one way per prey), so the
pack runs round you. The fight's sub-states guide it: **Circle** keeps the
moving place, **Attack** is its turn (one at a time: `attackers = 1`; the next
one up creeps in partway), a pounce from the ring or a run in and a bite,
and **Recover** runs back out to the ring.

**Packs**: `spawn_pack = { size = [min, max], with = { … }, rest = { … } }` on
a type: the `spawnpack <type>` console command (NpcManager::spawnPack) makes
every one `with` names (the one it has fewest of leads, in the middle), then up
to the size picked by weight from `rest`, spread round, all with one home. A
wolf pack: 3 wolves and a Bladefang, then 1 to 3 rune wolves of any kind.
`spawn` makes one at a time.
Roaming groups (roaming.toml) still make their own packs.

**Rune casters**: `body.rune` (fire, frost, storm, nature: `RUNE_NAMES`) and
`rune_color` pick the glyph painted on a rune model's forehead. The model
(`tools/import_monster.py --runes`) is the plain one with its forehead's
faces tagged as the canvas and its eyes tagged, in each vertex's spare byte;
the shader paints the glyph (npc/NpcTypes.h `RUNE_GLYPHS`, 7 x 7 cells) onto
the canvas from where each pixel is at rest, so it bends with the head.
Where it goes: body `rune_at`, `rune_axes`, `rune_cell` (the wolf's forehead
by default; the same values the model was imported with). It glows in its
colour, and as the monster casts (its `casts`, or a swing with a `spell`)
its eyes light up in it, fading after (`Npc::eyeGlow`, main.cpp). Settings >
Characters > Rune glow: Plain paints the rune in, lit like the body, and
leaves the eyes alone.
The four rune wolves: Emberfang (firebolts), Frostfang (ice spikes, a frost
nova up close), Stormfang (spark fans), Mossfang (spore clouds, bark skin).
