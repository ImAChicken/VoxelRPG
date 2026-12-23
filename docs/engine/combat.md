# Combat

## Melee movement and impact

Grounded player light swings carry 38% of walking velocity capped at
walk speed before scaling. Sprint carry stays separate. After contact
and the lunge, movement input blends back in immediately on lights and
after 38% of recovery on heavies. The animation fades into locomotion
over up to 120–230 ms depending on speed. Dodge clips blend into gait
from 72% on sidesteps and 84% on rolls. Script command `dodge N`
takes 1 forward, -1 back, 2 right or -2 left relative to the camera.

Impact.h scales default melee hit-stop, hurt pose and clean-hit shake
from 85% to 130% around a neutral 1.5 kg. Explicit hit-stop values
keep their authored timing. Damage, poise and dodge immunity are unchanged.

## Combat testing

`kit weapons` gives one of every player weapon including the iron axe.
It skips NPC-only attacks and leaves inventory untouched if space runs out.

Open the console with the grave key. The leading slash is optional.

| Command | Adds to the player inventory |
| --- | --- |
| `kit food` | Six of each of the four strongest distinct meals |
| `kit potions` | Six of each recovery drink (Beer, Soda and Energy Drink) |
| `kit combat` | Both packs in one command |

Use `give renewal_charm 1 player` and `kit charm 1 1 renewal_charm` to
equip Renewal in loadout 1. While carried, it heals 3 HP/s on the active
loadout, even outside combat. Duplicate slots give no extra healing.

Each meal heals for its first 15 seconds. Eating another meal starts only
that meal’s timer. Max health and stamina last for the full buff duration.

Meals rank by combined bonus health and stamina, then regeneration,
duration and ascending item ID. The commands use the loaded item definitions.
If the complete request cannot fit, the inventory stays unchanged. Eat one
of each meal for all four buffs. Drinks still use the regular gulp action.
No equipment or quick slots are reassigned.

The gold bar tracks current poise and turns red below 30% on the player.
Enemy and boss poise appear below their health. Status labels show remaining
seconds, with green marks for beneficial effects and red marks for harmful
ones. Ward has its own timer. Meal timers remain above the bars.

Rolls travel 20 voxels over half a second without directional input after
launch. Hold a movement direction to steer out during the last 28%. The
invulnerability and perfect dodge windows and stamina costs are unchanged.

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
| The weapon grows | Player melee adds 15% length on lights and 25% on heavies, including air swings. Each focus pip adds 50% of base length (three pips on heavy give 2.75×) and full charge adds another 40%. It grows through the wind-up, holds through the hit and draws back in the recovery (`AttackState::grow`). Its hit boxes grow with it (`hitshape::weaponBoxes`), so its reach does; fists and other no-model hits reach further by the same |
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

## Two-handed weapons and the left trigger

(Eddie, 2026-12-17: "since we are making the new warhammer and it is a 2
handed weapon, it has access to left trigger. left trigger should summon the
3 second delay lightning strike where the caster is looking ... after using
this spell, they can use right button and trigger to chain into new
combos".) An item with `two_handed = true` holds both hands: in combat no
off hand shows or guards with it (`Player::offhandInCombat`), and if it has
a move of its own (a `spell`, a `cast`, `special = "heavy"`) LT is that,
whatever the loadout's off hand holds (`CombatKit::special`). Without one,
LT stays its block.

The **Storm Warhammer** (items.toml `storm_warhammer`, model
`tools/gen_held_models.py storm_warhammer()`) is the first: the electric
summoner's, and anyone's who takes it. A bigger hammer than the iron one,
with the warhammer's moves (movesets.toml `storm_warhammer`) and:

| Move | What it does |
|---|---|
| LT: Call Lightning | the hammer raised to the sky (cast pose `skyward`); a mark on the ground where you look, up to 70 voxels, and 3 s later a bolt falls on it: everyone in it is hit, guarding or rolling or not (spells.toml `call_lightning`, `delivery = "ground"`; ground_effects.toml `lightning_strike`). Run |
| RB during it: Thunder Swing | the hammer swung forward, throwing a bolt of lightning ahead (spells.toml `thrown_lightning`: a shock projectile, through the first body; cast by the swing, `cast_spell`, so no mana). RB again: the other way, another bolt, and round again for as long as the stamina lasts (18 a swing). RT from any of them: Thunder Slam (Eddie: "this can be spammed continuously until running out of stamina") |
| RT after a Thunder Swing: Thunder Slam | the end of the chain: the hammer into the ground. At once, everything standing within 16 voxels is hit and thrown up (ground_effects.toml `thunder_quake`, react launch); 0.55 s later lightning falls on them, in the air or not (`wolf_call`, unavoidable, slams them down), and calls one lightning wolf (npcs.toml `wolf_rune_storm`, the Stormfang) on your side for each focus pip the slam spends, for 40 s (Eddie: "number of pips indicates how many allied lightning wolves spawn") |
| RT during it: Stormfall | the hammer slammed into the ground: a crackling ring runs out all round (ground_effects.toml `storm_ring`), and a second phase of lightning: bolts round you 22 voxels out, falling one after another from straight ahead, each 0.7 s after its mark (`storm_bolt`). 2 bolts, and 2 more for each focus pip the slam spends: 3 pips, 8 (Eddie: "Depending on number of pips, lighting will increase") |

The rest of the hammer is the iron warhammer's moves, each its own copy
(movesets.toml `like = "wh_..."`: the iron attack's numbers and pose, with
its own name, links and lightning), so its heavies bring lightning in their
own shapes, more bolts for each focus pip they spend (ground_effects.toml
`storm_bolt`), and three of them chain on into Thunder Swing with RB:

| Move | How | Its lightning | Then |
|---|---|---|---|
| Rising Thunder | RB, RT | a line racing out ahead (3, +1 a pip) | RB: Thunder Swing, throwing lightning up after them |
| Storm Hammerfall | RT, or RB RB RT | a crown all at once round the impact (3, +1 a pip) | RT: Storm Earthshaker |
| Storm Earthshaker | RB RB RB RT, or Hammerfall RT | the shockwave, then spokes walking out behind it (4 spokes of 3, +1 spoke a pip) | RB: Thunder Swing |
| Thunder Meteor | in the air, RT | a spiral winding out from where you land (6, +2 a pip) | RB: Thunder Swing |

(Eddie, 2026-12-18: "we may want a few more dynamic lightning patterns for
each additional spell".)

An attack can also cast a spell as it swings: `cast_spell = "<spell>"`
(movesets.toml) casts it at the strike from the swinger, the way they face
and aim, without mana (`Simulation::castEffects`); the blade still hits.

A cast chains on like an attack: a spell's `next_light`, `next_heavy` and
`combo_from` (spells.toml) are attacks of the movesets, taken from
`combo_from` s into the cast (`combat::advanceAttack` treats a cast like a
ground attack). Mana and the cooldown (4 s) are the spell's.

## Rimeheart Staff

Use `give ice_staff 1 player`, `kit weapons` or the Test Play kit.
The two-handed staff shares the Martial Staff's five-strike chain and its
heavy branches (below), each in frost, and has its own running vault and leap. Both use the retimed Heaven Sweep
(0.40–0.59 s contact). The ordinary quarterstaff is still available.

| Input | Effect |
|---|---|
| LT | Frostbind freezes nearby enemies for 1.2 s within 16 voxels. Costs 24 mana with a 6 s cooldown. Follow with light for Ice Lance or heavy for Glacier Break. |
| Third light | Ice Lance pierces two targets and slows by 35% for 2 s. |
| Fifth light | Winter Sweep slows nearby enemies by 45% for 2.5 s. |
| Heavy alone, or after the fourth light | Hold to charge Glacier Break. Three ice eruptions advance in a line, plus one per focus pip. Light restarts the chain; heavy again: Glacial Drive. |
| Heavy after the first light | Frost Lift launches them, a spike of ice under where they stood. |
| Heavy after the second light | Frozen Sweep knocks them down in a ring of four eruptions (+1 a pip). |
| Heavy after the third light, or after Glacier Break | Glacial Drive breaks guards and throws an ice spike ahead. Heavy again: Permafrost. |
| Heavy after the fifth light, or after Glacial Drive | Permafrost: the staff's shockwave and a ring of six eruptions (+2 a pip). |
| Running heavy | Ice Vault (tap: an eruption where it lands) or Avalanche (hold: a line of three, +1 a pip). |
| Air heavy | Ice Shelf creates a landing ring of five eruptions plus one per focus pip. |

The weapon and moveset use `ice_staff`. The attacks inherit martial poses
in movesets.toml. Spells live in spells.toml and both heavy patterns use
`rime_fracture` in ground_effects.toml. No encounter drop is assigned yet.

## The Inferno Blade

(Claude, 2026-12-19; Eddie: "a fire sword with similar abilities to the
hammer".) The Flame Tyrant's ([the second golden pole](../world/corruption.md)),
and anyone's who has it (items.toml `inferno_blade`, two-handed, in the Test
Play kit). It's the Storm Warhammer's tree on the sword's quicker, lighter moves
(movesets.toml `inferno_blade`, attacks `ib_*`, each `like = "sword_..."`), in
fire: pillars of flame (`look.pillar`) where the hammer has bolts. Every hit
sets the target burning (`burn`, 3 a second for 3 s), its ground fires too.

| Move | How | Its fire | Then |
|---|---|---|---|
| Call Inferno | LT | a pillar of flame where you look, 3 s later (`inferno_strike`, unavoidable) | RB: Flame Wave; RT: Firefall |
| Flame Wave | RB during it, again and again | each cut throws a wave of fire ahead (`flame_wave`, 16 stamina) | RT: Inferno Slam |
| Inferno Slam | RT after a Flame Wave | all round thrown up, then a burst of flame, and an Emberfang for each focus pip | |
| Firefall | RT during the cast | a ring of fire, then 2 pillars round you, +2 a pip | |
| Rising Flame | RB, RT | a line racing out ahead (3, +1 a pip) | RB: Flame Wave |
| Flamefall | RT, or RB RB RT | a crown round the cut (3, +1 a pip) | RT: Eruption |
| Eruption | RB RB RB RT, or Flamefall RT | the ring, then spokes (4 of 3, +1 spoke a pip) | RB: Flame Wave |
| Inferno Plunge | in the air, RT | a spiral from where you land (6, +2 a pip) | RB: Flame Wave |

A burning blade flames along its length (particles.toml `blade_flame`, from
where it's drawn); a weapon that's only drawn (the Flaming Fist) at the fists.

See [Elemental weapon visuals](../rendering/weapon-effects.md) for adding emitters, arcs and slash colors.

## The martial staff

The quarterstaff item, shown as the Martial Staff (moveset `martial_staff`,
attacks `ms_*`), in the style of Black Myth: Wukong's staff:

| Attack | |
|---|---|
| Staff Strike, Backswing, Low Strike, Whirl, Heaven Sweep | the five-strike light chain; the Whirl hits twice, the Sweep stumbles them. Each builds focus |
| Smash | the heavy from standing, or after the Whirl: the Smash stance. Raised high and brought straight down; hold to charge; it spends the focus the strikes built, the staff growing with every pip. Heavy again: Pole Drive |
| Rising Staff | heavy after the Staff Strike: launches them (jump after it and keep hitting) |
| Leg Sweep | heavy after the Backswing: low and wide, knocks down |
| Pole Drive | heavy after the Low Strike or the Smash: breaks guards. Heavy again: Staff Quake |
| Staff Quake | heavy after the Heaven Sweep or Pole Drive: a shockwave all round knocks everyone near down (ground_effects.toml `staff_quake`, a smaller Earthshaker) |
| Vaulting Strike, Leaping Smash | running, tap or hold heavy |
| Air Strike, plunge | in the air |

Each heavy after a light is its own, as the sword's and the hammer's are (Claude, 2026-12-21; Eddie: "as complete
as the sword and hammer"); heavies from a stand chain Smash, Pole Drive, Staff Quake. The new moves use the
hammer's and sword's clips (anim_map.toml `ms_rising`, `ms_sweep`, `ms_drive`, `ms_quake`), each hit window at its
clip's measured strike. Only the Smash stance for now; Wukong's Pillar and Thrust stances, the staff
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

## People who fight: the bandits

![The seven, by what they hold](images/bandits.jpg)

Eddie, 2026-12-22: "Let's do sword, sword and shield, hammer, martial staff, ice staff, flame fists, and bow." They all wear the same
clothes ([avatars](avatars.md)), so what they hold and how they move is what tells them apart.

| Type (npcs.toml) | Holds | Goes about it |
|---|---|---|
| `bandit` | Sword | Cuts in twos and threes, now and then a dash slash from further off |
| `bandit_shield` | Sword and shield | Comes in behind the shield and stands in front of the others. Never rolls. Get round it, or break its guard |
| `bandit_brute` | Warhammer | Few blows, most of them heavy and held back first (the warning). Hard to stagger |
| `bandit_staff` | Martial staff | Long strings of quick strikes from further out than a sword reaches, a vault in, a roll out |
| `bandit_frost` | Rimeheart staff | Keeps 26 to 62 voxels off and throws ice, which slows you for the others; freezes whoever gets close. Fights with the staff if it's caught |
| `bandit_fist` | Flaming fists | Runs in with a dash punch, a flurry in your face, and rolls away. Sets you alight. Two may be at you at once |
| `bandit_archer` | Bow, then a dagger | Keeps its distance and shoots |

The Bandit Captain (the tower's roof) is their `leader`: when he's killed, those with him lose their nerve for 4 to 7 seconds. They back off
behind their guard and don't attack (`Combat::shaken`).

How a type handles its weapon is `fight = { … }` on it (`NpcType::Fight`); what's left out is a sword's:

| Field | |
|---|---|
| `reach` | voxels: close enough to swing (13) |
| `heavy`, `hold` | how often it opens with a heavy (0.25), and s it holds one that charges |
| `combo`, `combo_chance`, `finish` | presses after the first at most (1), how often it goes on at all (0.5), how often the last is a heavy |
| `roll` | of the attacks it answers, how many it rolls from; the rest it guards (0.5) |
| `guard` | how much of its waiting and closing in it spends behind its guard |
| `slip` | how often it rolls away once its attack's done |
| `rush`, `rush_from` | how often its turn is a run in and its weapon's running attack, from how far off |

`style = "caster"` keeps its distance (`range`) as an archer does and casts one of its `casts` that suits, by chance.

`bandit_test` sets each against someone and compares how they go about it, then all of them as a gang.

## Monster moves: swings, gap closers, packs and runes

A monster with its own model (no weapon of ours) fights with `swings` in
npcs.toml (`Simulation::swingTick`): a clip, when in it the blow lands
(`hit_at`), its reach and arc. Each swing can also say:

| Field | |
|---|---|
| `range = [min, max]` | how far the target may be for this swing to be picked (default `[0, reach]`). A swing whose min is over 0 is a **gap closer**: picked from out of reach (npc/States.h `gapCloser`): while running in (decided once an approach, `GAP_CLOSER_CHANCE`) or on its turn |
| `leap = { at, speed, lift, aim }` | at `at` s into the clip it springs `speed` vox/s along the way it faces (under 0: back) and `lift` up (gravity 40: lift 18 peaks about 4 vox). `aim` (default on for a forward leap): no faster than lands it half its reach short of the target |
| `hit_at = -1` | no blow at all: a move (the hop back) |
| `leap.slam`, `land` | driven down at `slam` vox/s from the top of the leap; with `land = true` the blow falls as it touches down, however long that takes |
| `track` | how long it keeps turning after its target. Past that its way is set: step aside |
| `ground`, `ground_at` | a [ground effect](ground-effects.md) left as the blow lands, that far ahead (a shockwave) |
| `id`, `next`, `next_at`, `next_chance` | the swing it may go straight on into, and when: a combo. A swing with `weight = 0` is only ever reached this way |
| `status = { status, amount, time }` | left on whoever the blow lands on, unless they guarded it: poison, burn, slow … (the [ground viper](chain-bodies.md#the-ground-viper)'s bite) |
| `least`, `most` | how many must be knotted with it: a [viper ball](chain-bodies.md#the-viper-ball)'s swings, and one alone's |
| `below`, `every` | only under this share of its health; not again for this many seconds |
| `opening = true` | what it does first in a fight (a roar) |
| `poses` | the swing posed by hand instead of one clip running: see below |

**Posing a swing** (`poses = [[at, clip, t, ease], ...]`): at `at` s into the
swing, the body is as `clip` has it `t` s in. Between two poses of one clip the
time runs from one to the other, so a wind-up can crawl and the blow snap, and
it can run backwards (the King's backswing is his club swing in reverse).
Between two clips it crosses over in 0.14 s. `ease` is 1 to gather speed, -1 to
slow down. With poses, leave `speed` alone: every time is then in real seconds.
`monster_test --swings <npc type> <file.png>` draws them all, a row a swing, and
`monster_test --sheet <model> <file.png> <clip> ...` a model's clips.

**Weight** (`body.motion`, `character/MonsterMotion.h`): a layer over the clips
for a body that looks stiff. The drawn body swings round after the way it
faces, chest first, its feet stepping. Its legs point the way it's going while
its chest stays on you. It leans into starts and out of stops. The bones in
`swing` (a head, arms) lag on springs. It stretches in the air and squashes as
it lands. A hit rocks the bones in `spine` in place of the hit clip. `turn`,
`lean`, `loose`, `squash` and `flinch` say how much. It only changes the
drawing, never what's hit, so it works the same for a server's monsters. Settings >
Characters > Monster motion: Plain shows the clips alone. For the feet not to
slide, `clips.walk_speed` and `run_speed` must be the speeds the clips really
show.

**On four legs** (`motion.four = true`, the wolves) the layer works on the whole
body. It points the way it goes, banks into turns, bends along the bones in
`back`, tips with its speed and lies along the slope under it. The bones in
`spine` are its neck, which turns to keep its eyes on you. Two more things help:
`body.accel` (vox/s²) gives it a moment to get going, stop and come round, and
`clips.calm` / `clips.wary` are ways of standing about, out of a fight and in
one. A hunter waiting its turn in the ring now and then stops and snarls, or
darts in and breaks off (npc/States.cpp `Quirk`).

**The Mushroom King** uses all of it: a punch and the club up close, each of
which may run on into a backswing and an overhead slam (a wave runs out ahead:
jump it), a stamp for anyone behind him, a hop back. From further off he rushes
in behind a punch, or leaps and comes down on you with a ring of dirt. Under
half his health he leaps again at once.

The wolves: a snap (which may run on into the lunge), a lunging bite (`leap` with no lift), the **pounce**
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
Characters > Rune glow (the [moon serpent](chain-bodies.md#the-moon-serpent)'s lights too): Plain paints the rune in, lit like the body, and
leaves the eyes alone.
The four rune wolves: Emberfang (firebolts), Frostfang (ice spikes, a frost
nova up close), Stormfang (spark fans), Mossfang (spore clouds, bark skin).
