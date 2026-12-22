# Ground effects

**Status: step 1 built, and the lightning strike** (Eddie and Claude,
2026-12-17): rings that act as their front passes (the shockwaves) and
circles that strike once when their telegraph runs out (Call Lightning).
The rest of this page is the plan, marked as it's built ("Built so far"
below).

A *ground effect* is anything left on the ground that does something and
has a condition for being destroyed. It doesn't have to be magic. A hammer's
shockwave running out along the ground is a ground effect; so is a fire left
burning, a trap, a spot marked for a lightning strike, or a summoning circle
that calls up monsters until it's broken. (Eddie: "Anything left on the
ground that has an effect and a condition for the stateless object to be
destroyed. For things like the warhammer's ground attack ...")

It was first called a rune; Eddie chose "ground effect" (2026-12-17), since
"rune" reads as magic and already means the rune wolves' glyph
([combat](combat.md) "Monster moves") and a spell delivery. In game, the
magic-looking ones can still be called runes.

## Built so far

| Part | Where |
|---|---|
| Definitions | `data/registry/ground_effects.toml` (reloads with F6), `game/GroundEffects.h` (`gGroundEffects`) |
| Placed ones and their tick | `Simulation::leaveGround`, `runGroundEffects`, `groundEffects()` (`Simulation::GroundEffect`) |
| Left by attacks | movesets.toml `ground_effects = [{ id, at, where, offset }]` (`AttackDef::grounds`), `Simulation::leaveAttackGrounds` |
| Left by spells | spells.toml `delivery = "ground"`, `ground = "<id>"`: on the ground where the caster aims (`SpellSystem::deliver`, `SpellWorld::spellGround`) |
| Spells' zones | every `area`, `wall` (with effects) and `rune` spell is a ground effect `spell:<id>`, made from spells.toml when ground_effects.toml loads (`Registry::load`); run by `Simulation::runZoneGround`, its effects the spell's own (`SpellSystem::apply`, `reaches`, `runeOff`, `zoneEnd`); drawn in main.cpp's spell pass (a rune's turning rings, a wall's strip, an area's ring) |
| What it looks like | main.cpp: a ring's `look.particles` along its front; a circle's `look.mark` (its edge, a glyph, and a ring closing in as the telegraph runs out, flashing faster); `look.bolt` (a bolt from the sky when it acts, with a flash on the ground); `look.pillar` (a pillar of fire out of the ground instead, with `fire_pillar` particles); `look.act` particles; `look.shake` for the camera. Placeholder drawing (`BoxRenderer` lines) until step 3's decal shader and models |
| Sound | a blast where it acts (audio/SoundDirector `GroundActed`) |
| Its events | `SimEvent::Kind::Quake` when it's left, `GroundActed` when a circle acts (`count`: bodies hit), both with `ground` (which one) |
| Test | `tests/ground_effect_test.cpp`; `boss_test` (the greatsword's slam: reached standing, jumped, out of range); `magic_test` (areas, runes); `net_test` (a rune's copy on a client) |

Built: `shape = "ring"` with `trigger = "front"`, `shape = "circle"` with
`trigger = "once"`, `radius`, `telegraph`, `unavoidable` (no guard or roll
saves you: `combat::shotHit`'s `unavoidable`; only the moment after getting
up does), `grow`, `arc`, `ground_only`, `reach_height`, `touches =
"enemies"` (the owner's side decides), `effects` (damage, poise, knock,
react), `ends` (`grown`, `seconds`, `triggers`), short-lived only (gone
when the chunk under it unloads), `where = "ahead"` / `"round"` in attacks,
sets of them from one attack (`count`, `per_pip`, `spread`, `stagger`,
`pattern`: ring, line, spokes, spiral),
summons when one acts (`emit`), and (2026-12-21) `shape = "circle"` or
`"strip"` (`width` long across its facing, `radius` either side) with
`trigger = "every"` (`every` s) or `"enter"` (the first body in it, past its
telegraph), the spells' zones among them.
On a server (built 2026-12-18) they run on the server only; each client
gets a copy to draw when one is left and is told when it goes off (see
[Multiplayer](multiplayer.md) "Ground effects"). Console: `ground <effect>
[distance] [pips]` leaves one ahead of you (an admin's, on a server).
Not yet: a damage type (the strike is plain damage, not shock against
resistances). The loader reads the rest and says in the log what isn't built yet; a
definition that uses a part not built is never placed.

In the game: `earthshaker` (the warhammer's heavy from a stand, `wh_quake`)
and `greatsword_slam` (the Crypt Lord's slam, `gs_slam`), with the numbers
their attacks had as `effect_*` fields: they play exactly as before
(`boss_test` and `hit_test` print the same). `lightning_strike` (Call
Lightning: radius 18, 3 s, unavoidable) and `storm_ring` (Stormfall's ring)
are the Storm Warhammer's: [combat](combat.md) "Two-handed weapons and the
left trigger".

A placed one keeps, besides what makes it, the bodies it has already hit
(a ring's front reaches each body once). That's a record of what it did,
like a hit's damage, not state it acts from.

## Why one system

Today three separate pieces of code do versions of this:

| What | Where | What it is |
|---|---|---|
| Spell zones (moved onto ground effects 2026-12-21) | were `sim/SpellSystem` (`Zone`: the `area`, `wall` and `rune` deliveries) | a circle or strip that acts every few seconds, or a spell rune that arms after 0.6 s and goes off under the first enemy |
| Shockwaves | `Simulation::quake` / `runWaves` (`effect = "shockwave"` on an attack) | a ring running out along the ground from a slam (the warhammer's Earthshaker, the greatsword's slam); it hits feet on the ground as its front passes, so you can jump it |
| Short-lived structures | `StructureManager::tick` (`lifetime`, kind `effect`) | real voxels that go after a while (the ice spike a spell leaves) |

Ground effects make the first two one thing, built from data, and can place
the third.

## Stateless

A placed ground effect is only:

- which one it is (its definition in `ground_effects.toml`);
- where it is and which way it faces;
- who left it (its owner, and their side);
- when it was placed;
- how strong it is (a charge's power, a boss's phase).

Everything it does at any moment (how big its ring is, whether it's armed,
when it next acts, which frame of its animation shows) follows from those
and the time since it was placed. Nothing else is kept on it.

That's what makes it cheap on a server: placing one is one line sent to
every client, and each plays the rest out the same way. The only things
sent after that are the moments that end it early (set off, broken,
dispelled), since those depend on the world.

What it *does* can still leave state elsewhere (a hit's damage, a status on
a body, a structure placed, NPCs summoned), but that state belongs to those
things, not to the ground effect.

## How long they last

Two kinds (Eddie: "an additional persistent type ..., but most should only
last a short while and can be destroyed with chunk unloading"):

- **Short-lived** (the default): never saved. When the chunk it's in
  unloads, it's gone. Nearly every combat ground effect is this kind.
- **Persistent** (`persistent = true`): saved with the chunk it's in and
  back when that chunk loads, still counting its age (a trap, a ward on a
  door). Being stateless, saving one is only its few values and its age.

## Its life

```mermaid
flowchart LR
    placed[Placed] --> tele[Telegraph]
    tele --> armed[Armed]
    armed -->|its trigger| acts[Acts]
    acts -->|again| armed
    acts -->|an end condition| ends[Ends]
    armed -->|an end condition| ends
```

- **Telegraph:** how long it shows before it can act, so a player can see it
  coming (a lightning mark on the ground before the strike).
- **Armed:** it acts when its trigger says.
- **Ends:** when any of its end conditions is met; it may act one last time
  as it goes (an `on_end` effect, or another ground effect left behind).

## A definition (`data/registry/ground_effects.toml`)

A sketch of the format: names and fields to settle as it's built.

```toml
[[effect]]
id = "earthshaker"              # the warhammer's Earthshaker
shape = "ring"                  # circle | ring | strip | arc
grow = { from = 0, to = 40, speed = 60 }   # vox and vox/s: the ring runs out
arc = 180                       # degrees either side of its facing (180: all round)
trigger = "front"               # front | enter | every | once
touches = "enemies"             # enemies | allies | all | none (only its look and shake)
ground_only = true              # a body in the air isn't touched: jump it
effects = { damage = 18, poise = 30, react = "knockdown" }
ends = { grown = true }         # when the ring reaches its full size
look = { decal = "crack_ring", particles = "dust_ring" }

[[effect]]
id = "lightning_strike"         # the electric summoner calls a strike down on a spot
shape = "circle"
radius = 18                     # 12 ft across: too big to step out of
telegraph = 3.0                 # s: the mark brightens, then the bolt falls
trigger = "once"
unavoidable = true              # a guard or a roll doesn't save you: only being out of it
effects = { damage = 45, type = "shock", react = "knockdown" }
ends = { triggers = 1 }
look = { decal = "glyph_bolt", model = "lightning_pillar", clips = { act = "strike" }, light = [0.6, 0.8, 1.0] }

[[effect]]
id = "summoning_circle"         # calls up adds until it's broken
shape = "circle"
radius = 10
emit = { summon = "crypt_skeleton", every = 6, alive = 3, total = 9, with_effect = true }
breakable = { hits = 3 }        # only effects marked breakable can be broken
ends = { seconds = 60, owner_dead = true }
look = { model = "summon_stones", clips = { appear = "rise", idle = "pulse", end = "crumble" } }
```

### Shape

A circle, a ring that grows outward, a strip (a line between two points: a
wall), or an arc in front of whoever left it. Any of them may grow or shrink
over its life (`grow`).

### When it acts (`trigger`)

| Trigger | When |
|---|---|
| `front` | as the edge of a growing ring passes a body (each body once) |
| `enter` | when a body comes into it |
| `every` | every `every` seconds, to each body in it (fire on the ground) |
| `once` | once, when the telegraph ends (a strike) |

### What it does (`effects`)

The effects spells have already: damage of a type (less what the body
resists), poise, a reaction (stumble, knockdown...), push or pull, a status
(burn, slow, freeze, poison, silence, haste, stun), heal, ward. Plus:

- **place:** a structure (the ice spike), set down by the world and taken
  away by its own `lifetime`;
- **leave:** another ground effect where it acted, or where it ended
  (chains, like the spells' `on_hit` / `on_expire`);
- **cast:** a spell from it (spells.toml), as if it were the caster.

Who it touches (`touches`), and how a body can get out of it:

- `ground_only`: a body in the air isn't touched (a shockwave is jumped);
- by default a guard facing it and a roll through it work, as for any hit
  (`combat::shotHit`);
- `unavoidable`: neither does: the only way out is not to be in it when it
  goes off (Eddie: "a lightning strike that falls in 3 seconds. Players have
  no choice but to run"). Its telegraph has to be clear and long enough to
  run out of: the strike above gives 3 s for a radius of 18 (12 ft across).

### On the water

With `water = true` an effect lies on the water's top (leave it there) and is drawn as water, in main.cpp:

- A ring is a **wave**: a curling crest with foam, up over the shore it comes to. It meets swimmers at the surface as well as
  whoever's standing in its way. Jump it, or dive under it.
- A circle with `pull` is a **whirlpool**: it draws swimmers in and round, `pull` voxels a second at its strongest (a swimmer does 16, sprinting
  24), as far down as `reach_height`. With `core` it hurts only that near its middle.

The [moon serpent](chain-bodies.md#the-moon-serpent)'s `serpent_wave` and `serpent_whirl` are the two there are.

### Emitters (`emit`)

A ground effect can be an emitter: it brings things into the world while it
lasts.

- **Summons:** NPCs (npcs.toml types) on the owner's side, every `every`
  seconds, at most `alive` at once and `total` in all. With `with_effect`,
  they go when it ends; break the circle and its adds fall with it.
- **Projectiles or more ground effects:** fired or left every so often (a
  turret, a trail of fire behind a charge).

The schedule is part of the definition (when the next one comes is worked
out from the time), so the ground effect stays stateless. The summons are
ordinary NPCs, each remembering which ground effect made it.

### Breaking one (`breakable`)

Only ground effects marked `breakable` can be broken by attacks (Eddie:
"Players should only be able to break ones marked breakable"):
`breakable = { hits = 3 }` takes three hits. Everything else ignores
attacks and ends only by its own conditions.

### When it's destroyed (`ends`)

Any one of these ends it:

| Condition | Ends it when |
|---|---|
| `seconds` | its time is up |
| `triggers` | it has acted that many times (a trap: 1) |
| `grown` | a growing ring reaches its full size |
| `owner_dead` | whoever left it dies |
| `owner_range` | its owner is that far away |
| `dispelled` | a dispel reaches it |
| `ground` | the ground under it is broken |
| `summons_dead` | everything it summoned is dead |

Plus being broken (`breakable`), and, for short-lived ones, their chunk
unloading.

## How it looks

Ground effects are drawn and animated like anything else in the world, and
every part is optional:

- **A mark on the ground:** a decal that follows the ground's shape, drawn
  by its own shader from the effect's shape, size and age (a ring of cracks
  running outward, a glyph that brightens through its telegraph).
- **A model with animations:** a voxel model (`.vxm`, like held items) or an
  animated one (`.vmon`, like the monsters), with clips for its phases:
  `appear`, `idle` (armed), `act` (it goes off), `end`. Which clip shows,
  and which frame, comes from its age, so every client sees the same.
- **Particles:** emitters from particles.toml, fired at its phases (dust
  when the ring goes out, sparks as it acts).
- **Light:** a colour and strength, through the light the world already
  has for glowing things.
- **Sound:** played from where it is (audio/SoundDirector), by phase.

Each part respects its setting, as every effect does (Settings > Display >
Particles; a plain option for the decal's shader).

## How the existing pieces move over

- **The shockwave (done, step 1):** an attack's `effect = "shockwave"` is
  now `ground_effects = [{ id = "earthshaker" }]`, the wave's numbers moved
  from the attack into ground_effects.toml. It plays exactly as it did.
- **Spell areas, walls and runes (done, step 2, 2026-12-21):** each such
  spell leaves its own ground effect, `spell:<id>`, made from the spell
  (nothing to add to ground_effects.toml): an area is a circle acting every
  `every` s for its `duration` (no duration: once), a wall's effects a strip
  across the way for its `duration`, a rune a circle armed after 0.6 s that
  the first enemy in it sets off (its `on_hit` spell, or its effects round
  it), gone after 60 s if no `duration`. What they do to a body, and who
  they reach, are the spell's (`SpellSystem::apply`, `reaches`); `on_expire`
  still casts where one ends. The spell keeps its cost, cast and look. On a
  server they reach clients as any ground effect does (Msg::Ground), and a
  rune's copy goes when the server says it went off (`groundActedThere`).
- **The ice spike:** stays a structure, placed by a ground effect's `place`.

## Ground effects in attacks

Any attack can leave ground effects, so a weapon's combos can lay them as
they go (Eddie: "many opportunities for runes to be placed within the attack
combos"). In movesets.toml each attack lists the ones it leaves:

```toml
ground_effects = [
  { id = "crack_line", at = "strike", where = "head" },          # where the hammer's head comes down
  { id = "shock_ring", at = 0.45, where = "ahead", offset = 6 }, # s into the swing, 6 vox in front
]
```

- `at`: the strike (the attack's measured hit moment) or a time into it;
- `where`: under the weapon's head, ahead of the attacker, or round them;
- several at once (built): `count`, plus `per_pip` more for each focus pip
  the swing spent ([combat](combat.md) "Focus"), set round that spot
  `spread` voxels out from the way it faces, each `stagger` seconds after
  the last (a placed one's `delay`: it waits unseen until then). Stormfall's
  second phase of lightning is `{ id = "storm_bolt", where = "round", count
  = 2, per_pip = 2, spread = 22, stagger = 0.12 }`.
- `pattern` (built): how a set is laid out round the spot. `ring` (the
  default: `count` on a circle `spread` out), `line` (in a row straight
  ahead from `spread` out, `spacing` apart), `spokes` (`count` lines out,
  `steps` each, `spacing` apart; `stagger` per step, so every spoke walks
  out at once), `spiral` (a turn and a half winding out to `spread`). The
  Storm Warhammer's heavies use one each ([combat](combat.md) "Two-handed
  weapons"). A plunge leaves its ground effects as it lands.
- a circle with `telegraph = 0` acts on the tick it's left (Thunder Slam's
  `thunder_quake`: the ground hit at once).
- emitters (built for summons): `emit = { summon = "<npcs.toml type>", count,
  per_pip, life, spread }` brings that many on its owner's side when it acts
  (more for each focus pip the attack that left it spent), set round it
  `spread` voxels out, gone after `life` seconds. A summons carries nothing to
  loot. Thunder Slam's `wolf_call` brings one Stormfang a pip.

Whoever swings the weapon leaves its ground effects, so a player with the
same weapon fights the same way.

## For the electric summoner

The boss Eddie has in mind (an electric summoner with a modified warhammer)
is mostly ground effects. He's a person in a normal player model (not a
monster model), and his warhammer is an ordinary item: a bigger, more
dramatic warhammer than the iron one, with its own moveset. He can drop it,
and a player who takes it fights with his moves and leaves his ground
effects (Eddie: "so the player can take and use his weapon").

- his warhammer slam leaves an electrified ring;
- he calls lightning down on spots: 3 s to run, no blocking or rolling it
  (built: Call Lightning, the Storm Warhammer's LT, and so yours too);
- a crackling field stays until you break its totem (breakable);
- his adds come from summoning circles you can break.

## Build order (proposed)

1. The system, with the shockwave moved onto it (no change in how it plays).
   **Done** 2026-12-17.
2. The spell zones moved onto it. **Done** 2026-12-21.
3. Looks: the ground decal, models and their clips.
4. Emitters and summons.
5. The summoner's ground effects, once the boss is designed.

## Decided

- The name: ground effects (Eddie, 2026-12-17).
- Players get them through weapons (the boss's warhammer).
- Short-lived ones go with their chunk; persistent ones are saved with it.
- Only those marked `breakable` can be broken by attacks.
- Some can't be blocked or rolled through (`unavoidable`): you have to run.
