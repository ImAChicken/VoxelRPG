# Chain bodies: the serpents and the ground viper

A creature that's a line of bones instead of a skeleton with clips. Eddie, 2026-12-21: "It should be moved as a line
with bones. This should make it very easy to make it slither and move in patterns ... Each bone should probably get its
own hitbox and damage to do critical to the boss."

Try it: stand by a lake (deep water, 30 voxels across or more) and type `spawn sea_serpent 1 60`, or `spawn moon_serpent 1 60`.
Most of this page is the sea serpent; [the moon serpent](#the-moon-serpent) is the same line with another manner,
and [the ground viper](#the-ground-viper) a smaller one on the land (`spawn ground_viper 1 40`, anywhere),
which also comes by the twenty: [in a swarm](#the-viper-swarm) (`spawn viper_swarm`) or [knotted in a ball](#the-viper-ball)
(`spawn viper_ball`).

## How it works

| Piece | What it does |
|---|---|
| `entity/ChainBody.h` | The line: where each joint is, the frame each bone has, a box a bone, and each bone's share of a hit's damage. `Human::chain` |
| `npc/Serpent.h` | What moves it: finds its lake, picks its moves, says where the joints go |
| `Simulation::serpentTick` | Whom it's after, and what its mouth and body touch |
| `character/ChainSkin.h` | The model's bones from the line, with the jaw, fins and crest |
| `tools/gen_sea_serpent.py`, `gen_moon_serpent.py` | Make the models: 32 bones and about 2,000 flat-shaded triangles, 64 and 3,000; our own shapes (what they share is `serpent_shapes.py`) |
| `npcs.toml` `sea_serpent` | Its numbers (`chain = { … }`): F6 reloads them for the next one spawned |

## Moving

The head leads. Every joint behind sits exactly one step further back along the track the head made, so:

- Weaving the head from side to side makes the whole body **slither**.
- Letting the head rise and dip as it swims stands **arches** out of the water, and the body slides through them.
- A leap is one curve for the head to follow; the body pours over after it.

When it rears up, the neck is held between the head and a root under the water, and the coils behind work in place. The
line is then made right again: every bone its length, and none bent sharper than about 65 degrees at a joint, so spare
length makes a curve rather than a crease (`Serpent::straighten`).

The neck always leaves the back of the skull, and nothing further down may come into the head's space, so drawing its
head back bows the neck behind it (Eddie: "when it reels its head back it clips through its neck"). It only rears up
where none of its own coils are in the way. `SERPENT_DUMP=<dir> serpent_test` writes its mesh through a strike.

| Move | What you see |
|---|---|
| Swim | Round its lake, or round you |
| Rise, Sway | The head climbs out and watches you |
| Rear | Drawn back, mouth open: the warning (0.65 s) |
| Strike | The head thrown at where you were. Rolling saves you |
| Rest | Its head down where it bit, mouth open: the time to hit it |
| Dive, Breach | Under, lined up, and out in one arch over you |
| Reel | Its poise broken: dazed on the water for 4 s |
| Dead | It sinks, or lies where it is on land |

Every bone knows the ground under it (`Serpent::ground`, `offGround`), so it slides over the bed and the shallows, never
into the sand.

## Second phase: onto the land

Under half its health it's quicker, and the shore stops being safe (Eddie: "follow through with the lunge and launch out
of the water and slither on land"):

| Move | What you see |
|---|---|
| Launch | The same rear and warning, but the lunge doesn't stop: the whole of it comes out over you and down behind |
| Slither | After you in wide bends, faster than you walk and slower than you sprint; its moving body hurts. It sweeps past, loops and comes back |
| Rear, Strike | Up low, like a cobra, and a lunge that takes its whole body along. Get round behind it and it gives the bite up |

It goes round trees and walls rather than up them.

## Finding you, and losing you

- It notices you within `sight` (170 voxels) of its head, if nothing solid is between you.
- Then **it has no leash**: it follows you however far that is from its lake, so you can lead it away. In its first phase
  that only means along the shore.
- You lose it by getting out of its sight: behind something, or more than `keep` (280 voxels) away. It goes to where it last
  saw you and looks about for `forget` (10 s). The fight (the encounter, and its health bar) stays open till then.
- When it's lost you the fight ends and it goes home to its lake. If everyone's gone far off, it's simply back there.

It keeps to a round of its lake, as wide as the water goes at its narrowest. Loaded from a save out on the land, or with its
head over the shore, it finds the nearest lake again; it waits till all of that has loaded.

## On the line

In the golden pole's [glowing lake](../world/corruption.md) about two bites in three are the serpent (fish.toml
`[[monster]]`, `reel = false`: no reel window; `one = true`: none bites while one's alive in that world). The hook brings
it straight up: it's put lying under the bobber and rises there at whoever's fishing (`Simulation::landMonster`,
`Serpent::emerge`), so it's rearing over the water about a second after the bite. Once it's beaten, another can bite.

## What it leaves

20 Serpent Meat and the Serpent Head, both legendary (npcs.toml `prize`), floating on the water over where it died. Together
they make a pot of [Serpent Stew](cooking.md#serpent-stew). Each serpent leaves them, once.

## Being hit

Each bone has its own box, and a blade, an arrow or a spell is worth more or less by the bone it meets:

| Where | Share |
|---|---|
| Head, mouth open | 3 |
| Head | 2 |
| Neck | 1 |
| Body | 0.6 |
| Tail | 0.4 |

A hit on the head is marked critical (`HitEvent::crit`, `SimEvent::crit`): a gold flash and a bigger number. The bone is in
the event too, as a number under -1 (`ChainBody::jointOf`), so it's never taken for a person's limb.

## The moon serpent

![Looking at you at night, and a wave it's thrown at you](images/moon-serpent.jpg)

Eddie, 2026-12-22, with a painting of a gentle blue serpent: "We need more enemy variety. I think another serpent like this
would be good." There's one in each slice's mystery lake (`GameSession::tickMoon`; sky.dat `moon`, `moon_down`). It's put there when you
first come near, in worlds already made too. Killed, it doesn't come back.

**At peace** (`chain = { manner = "calm" }`). It means nobody harm. It swims by whoever comes to its lake, and every so
often puts its head out and looks at them for a while (`Watch`). At night its lights shine: the row down each side, its fins, sail and
feelers, and a glow on the water round it (npcs.toml `body.lights`; Settings > Characters > Rune glow turns it off).

**Hurt**, it fights whoever hurt it, and nobody else, and keeps to its lake. It fights with the water, from a way off:

| Move | What you see | What saves you |
|---|---|---|
| Jet | Rears up, mouth open, then a stream of water that starts beside you and sweeps across | Running away from the side it starts on |
| Surge | Rears up, then throws itself on the water: a wave rolls out ahead of it and up the shore. Three of them under half its health | Jumping it, or diving under it |
| Sweep | Its tail up out of the water (0.95 s), then round across the shore, low | A roll, or being out of its reach |
| Whirl | If you're in the water: round and round under you, and a whirlpool that draws you in. Its middle hurts | Swimming hard (sprint) out of it |
| Dive, Breach | Sometimes after a whirlpool: up through it in one arch | A roll |
| Rest | After a jet or a wave its head comes down near you, spent | The time to hit it |

Out of its sight for 14 s it's calm again, bears no grudge, and heals (about 45 s from nothing).

The jet is a spell (spells.toml `serpent_jet`), the wave and the whirlpool are
[ground effects](ground-effects.md#on-the-water) (`serpent_wave`, `serpent_whirl`): `chain = { jet, wave, whirl }` names them. Serpent.h only says
when and where (`Serpent::casts`), so another creature can be given others.

**Its silks.** The feelers, fins, sail and tail hang from its joints on strands of bones (`w<l|r|c><n>` in the model). Each trails
behind the way its joint's been moving (`ChainBody::drift`) with a slow wave running down it (`chainSkin`).

**Its lake.** It uses all of its water, not only a round in the middle: how far the water goes is kept 24 ways round
(`Serpent::shore`, `edge`; `roams`). Going round and never placed for a move, it comes straight at whoever it's after.

It leaves 10 Serpent Meat for now.

## The ground viper

![A ground viper, coiled and rearing](images/ground-viper.jpg)

Eddie, 2026-12-22, with a photo of a green bush viper: "I want a ground viper as well. Not a swimming creature. Not as big.
A smaller snake that attacks from the ground." It's about 14 ft long, in rows of raised leaf-shaped scales over a dark
skin, and as green as the grass.

It works the other way round from the serpents. They move themselves; a viper is an ordinary NPC with a monster's brain,
paths and [swings](combat.md#monster-moves-swings-gap-closers-packs-and-runes), like the wolves, and its line is only laid after its small
body (`npc/Viper.h`, `Simulation::layViper`; npcs.toml `chain = { manner = "viper" }`). So it can stand in trail and roaming groups, be
saved, and fight beside others with nothing more.

| Doing | How its line lies |
|---|---|
| Lying in wait | Coiled, its head on the ground at the edge. It only sees 38 voxels, so you can walk into one |
| Seen you | Its head up and swaying, tongue out, and a hiss: the warning |
| Coming | Its head leads, weaving, and every bone goes where the head went |
| Coiling | The root of its neck goes round in a closing circle, and the rest is drawn in along the same track |
| Strike | Head drawn back, mouth open (about half a second), then thrown at you and back. Sometimes two, one after the other |
| Spring | From further off: all of it leaves the ground at you |

Every bite is poison (a swing's `status = { status, amount, time }`, new, for any monster). A guard facing it takes the bite, poison
and all. Its way is set before the head goes, so a step aside is enough. It keeps its distance: get right on top of it
and it backs off to strike.

It lies low, so each bone's box is a post 9 voxels up (`chain.tall`): a sword swung at chest height still meets it. Its head
takes 1.75 of a hit's damage, 2.5 with its mouth open.

It's found singly or in twos a few steps off the slices' [trails](../world/trail-spawns.md), and among the roaming groups by day.
Its hisses were made for it (data/audio/sfx/viper/). It leaves nothing yet.

## The viper swarm

![The swarm streaming round someone](images/viper-swarm.jpg)

Eddie, 2026-12-22: "each snake should be individual. They should attack as a swarm with one snake taking the head position and the
rest running after breadcrumbs it places and attacking a player in range. If the head is attacked another will become the
head. This should effectively be a slithering swarm of snakes, but have a cohesive element to them."

Twenty small vipers (`viper_swarm`), each an NPC with a body, a bite and one health. `npc/ViperSwarm.h` is what makes them a swarm;
`Simulation::swarmTick` (sim/SimulationSwarm.cpp) runs it.

| Who | Does |
|---|---|
| The head | Leaves a breadcrumb every 2.5 voxels. In a fight it circles its prey, then runs through them and out the other side, over and over, so the whole stream pours round and over them. At peace it's an NPC like any and wanders |
| The rest | Run after the crumbs three abreast, each its own way back along them. The crumbs are ground the head has just crossed, so they need no paths of their own |
| Whoever has you in range | Breaks off, springs at you (its poison `snap`), and falls in again. At most 5 at once, one every 0.32 s, and none again for 2 to 4 s |
| All of them | See for each other: they go after whoever any of them can see within 46 voxels, and give up when none has seen them for 8 s |

**The head's hit:** killed or only struck, the next in line that isn't off biting leads, along the same trail, and the fight goes on.
One struck and not killed falls in at the back.

One hit kills any of them. A light swing gets through 3 at most, a heavy one 5 (`Simulation::cutsOnly`, the ball's too), or one wide sweep
would take half the stream. Standing still in it costs about 8 health a second, and poison. Lying still they nest round their
head, coiled. The last one left is a snake on its own. One bar, over the head, shows how many there are.

Nothing about it is saved: any within 90 voxels of each other fall in. On a server each snake is sent like any NPC, so a
player's copy needs nothing of its own.

There's one on each slice's map, by the big lake ([trail spawns](../world/trail-spawns.md)).

## The viper ball

![Twenty vipers in one ball, and its heads close to](images/viper-ball.jpg)

The same twenty snakes knotted into one ball: the first go at the swarm, kept as an alternate (Eddie: "Let's keep this one as an
alternate"). It isn't put anywhere yet: `spawn viper_ball`.

Eddie, 2026-12-22: "I want a viper swarm. 20 or so snakes that become this snake rat King ball. All the hairs should move
together in one clump if peices are broken or moved, they should return to the clump. Individual vipers can be killed with a
single hit."

Every snake in it is an NPC of its own (`viper_ball`, 1 health), so each is hit and killed by itself. What makes them one is
`npc/ViperBall.h`: any four or more near each other knot into a ball round one of them, its **heart**, which keeps the brain, the
walking body and the swings. The rest lie on paths of their own round the ball. It rolls as it goes, they creep along their
paths, and their heads stick out of it toward whoever it's after.

| What happens | |
|---|---|
| A snake's hit | It dies and drops out of the ball. A light swing cuts through 2 at most, a heavy one 4 (`LIGHT_CUTS`, `HEAVY_CUTS`), or a wide sweep would end it at a stroke. Blasts and other area spells get everything they reach |
| Each one killed | knocks another loose, three with a heavy swing |
| Pushed, not killed (Windburst) | Those it catches fly out of it |
| One that's loose | lands, slithers back and is drawn in again. Loose ones can be picked off, more to a swing |
| The heart's killed | The nearest snake takes over, on the same prey |
| Fewer than four left | They come apart, each a small viper with a bite of its own |

It **lashes out** with the heads nearest you, **rolls** at you from further off and on past (get out of the way), and bites
whoever's right up against it; all of it's poison. It hits by how many are left: 0.4 of its damage near the end, all of it with
twenty. One bar over it shows how many that is.

Swings say who they're for with `least` and `most` (how many are knotted). Nothing about the ball is saved: loaded
apart, they find each other again within 110 voxels. A server's players' copies are knotted the same way from where they
are, so they won't see exactly the server's tangle.

## Not done yet


- Something for the viper to leave. On a server a player's copy of it is posed there from what's sent; not tried with a real client.

- The moon serpent's own voice, and anything to do with it at peace besides watch it.

- A fight on the line before it comes up.
- Its own voice (its splashes are in: [Sound](sound.md#in-water)), and a death that shows off more.
- On a server its clients draw the body trailing after the head, not its real coils (`Serpent::drag`). Not tried with
  a real client.
- Spells that act on an area of ground find it by its head only.

## Testing

`serpent_test` runs it alone, against someone on the shore, in the water and walking about ashore, then leads it away and
hides: every bone keeps its length and stays out of the ground, none folds or jumps, it uses all its moves, loses you only
when it can't see you, goes home, comes up under a bobber, and each bone takes its share. In scripts, `watch sea_serpent`
keeps the camera on it and `wound sea_serpent 0.4` starts its second phase.

`viper_swarm_test`: twenty fall in behind one, stream along its trail, circle and bite someone from every side, change heads when it's
killed or struck, give up when they can't see you, and are never cut down at a stroke.

`viper_ball_test`: twenty set down apart knot up, move as one, lose snakes to single hits, never many at once, get back the ones knocked
loose or blown out by a Windburst, change hearts, and come apart at the end.

`viper_test`: it lies low until you're near, slithers, coils and strikes with its head really at you, poisons, can be guarded and hit
with a sword, keeps its bones right, and goes limp.

`moon_serpent_test` does the same for the moon serpent: it never harms anyone at peace, uses all its moves once hurt, its wave can be
jumped or dived under, its whirlpool swum out of, and it goes calm again. In scripts, `lake mystery 6` puts you on its shore and
`wound moon_serpent 0.9 me` has you hurt it.
