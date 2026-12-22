# Chain bodies: the sea serpent

A creature that's a line of bones instead of a skeleton with clips. Eddie, 2026-12-21: "It should be moved as a line
with bones. This should make it very easy to make it slither and move in patterns ... Each bone should probably get its
own hitbox and damage to do critical to the boss."

Try it: stand by a lake (deep water, 30 voxels across or more) and type `spawn sea_serpent 1 60`.

## How it works

| Piece | What it does |
|---|---|
| `entity/ChainBody.h` | The line: where each joint is, the frame each bone has, a box a bone, and each bone's share of a hit's damage. `Human::chain` |
| `npc/Serpent.h` | What moves it: finds its lake, picks its moves, says where the joints go |
| `Simulation::serpentTick` | Whom it's after, and what its mouth and body touch |
| `character/ChainSkin.h` | The model's bones from the line, with the jaw, fins and crest |
| `tools/gen_sea_serpent.py` | Makes the model: 32 bones, about 2,000 flat-shaded triangles, our own shapes |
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
| Dead | It sinks |

Under half its health it's quicker and rests less. It stays in its water; from the shore only its neck reaches you.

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

## Not done yet

- It isn't placed anywhere: it's a creature you spawn. Fishing it out of the blue lake is still to come (ROADMAP).
- Sounds, and a death that shows off more.
- On a server its clients draw the body trailing after the head, not its real coils (`Serpent::drag`). Not tried with
  a real client.
- Spells that act on an area of ground find it by its head only.

## Testing

`serpent_test` runs it alone, against someone on the shore and someone in the water: every bone keeps its length, none
folds or jumps, it stays in its lake, uses all its moves, and each bone takes its share. In scripts, `watch sea_serpent`
keeps the camera on it.
