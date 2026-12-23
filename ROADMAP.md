# VoxelRPG Roadmap

What's ahead. Finished work goes in CHANGELOG.md (newest first), not
here. Sections marked **Tabled** are agreed ideas parked for later; add
to them as new ideas come up. More than one agent may be working at
once: before starting an item, check HANDOFF.md "In progress" and
mark yours there.

## Ground effects (Eddie, 2026-12-17: "a new gameplay system", first called runes)
- **design** Anything left on the ground with an effect and a condition that destroys it: stateless (its
  definition, where, facing, owner, when, power), short-lived (gone with its chunk) or persistent (saved), drawn
  and animated, able to emit summons; only those marked breakable can be broken, some can't be blocked or rolled
  (a lightning strike in 3 s: run). Attacks lay them within combos; the electric summoner (a person, his bigger
  warhammer one you can take) is built on them. docs/engine/ground-effects.md "Build order".
- **step 1 done** (2026-12-17): the system, with both slams' shockwaves on it (CHANGELOG). Then the Storm Warhammer's
  LT, Call Lightning: circles that strike once after a telegraph, `unavoidable`, spells that leave ground effects,
  casts that chain into combos (CHANGELOG).
- **step 3** looks: the ground decal shader, models and their clips by age.
- **the Storm Warhammer's kit is built** (2026-12-17/18, CHANGELOG): Thunder Swings throwing lightning, Thunder Slam
  calling a lightning wolf a pip, its heavies' own lightning patterns (line, crown, spokes, spiral). Needs Eddie's
  hands on a controller for feel and numbers (all in movesets.toml / ground_effects.toml).
- **step 4** emitters and summons (summons built: `emit`; strips, `enter` / `every` built with step 2, 2026-12-21); then `breakable`, `persistent` (saved with the chunk),
  `where = "head"`, a damage type on effects (the strike as shock against resistances).
- **step 5** the summoner's ground effects, once the boss is designed.

## Multiplayer (Eddie, 2026-12-17: "Make sure everything works on multiplayer")
What runs where and what works on a server: docs/engine/multiplayer.md. Parts 1 and 2 are done (CHANGELOG
"Multiplayer pass"). Left:
- **Try it on two machines** (Eddie): riding the ATV over real lag (the steering's predicted; check it doesn't
  jitter), talking to villagers, the Build tab with the build camera, an admin's dev fill.
- **The golden pole over two real machines** (Eddie): net_test runs it end to end, but nobody has crossed into a
  pocket on a server with a real game yet (the seamless swap: the watch connection near the circle).
- **The camera spinning near a gate on a server** (Open issues below): needs seeing in game.
- A stricter fishing server (rolling the catch itself) if it's ever played with strangers.
- **Into another game's server, after the first step** (built 2026-12-20: a 45 s seamless way to one of its instances
  or kept worlds, picked from a list, for the player who opened it; the way home seamless too, and the character's Join
  page: docs/engine/characters.md; the server's main world in the list 2026-12-21). Still to come: others
  walking the same way (now only the connecting player); taking the old address-only gate path out (`Realm::servers`);
  a server setting to keep its own copy of characters (Eddie chose taking them as they come for now).
- **Open to LAN on two machines, again** (Eddie): his first try (2026-12-23, the Linux laptop hosting, the Windows one joining) found four bugs, fixed the same day
  (CHANGELOG). To check on the laptops: closing LAN on Linux, and the gate both ways. Later: friends' games finding yours without typing an address.
- **Characters on two machines** (Eddie): walk a new character through a gate onto a friend's server and back.

## Avatars (built 2026-12-14: CHANGELOG "Avatars"; docs/engine/avatars.md)
- Keep the body surfaces smooth and the four meshes at their current resolution. Add pixel detail and angular
  forms to clothes, hair and accessories. Review intersections between fringes, extensions, collars and long
  shirts across poses. Expand interchangeable clothing, hats and face accessories.
  Add live garment thumbnails and reactions driven by dialogue.
  Keep OG saves and NPCs working until a migration is agreed.
- Hair bones, wind, generated fringe motion and garment clearance implemented.
  Check extreme poses and close-fitting accessories (docs/engine/avatars.md).
- Check sleeve and hem corrections at extreme poses. Tune Woman flannel
  length and collar height. Check armour seams on extreme builds and
  hair against packs before expanding the equipment catalogue.
- Dusk Guard opts into creator presets. Profile crowd detail before wider use.

## Wolves (built 2026-12-13: CHANGELOG "Wolves and the Bladefang")

Built since: the pounce, hop back and dash cut, packs (`spawn_pack`), the four rune wolves, pelts, meat and bones
(CHANGELOG "Wolf moves, packs, rune wolves").

Built since: the hunt (style "hunt": the ring round the prey, one darting in at a time, back out).

Next:
- Hunting before the fight: stalking (low, slow, downwind) until one breaks cover; the ring tightening as the prey
  tires or bleeds.
- A howl that calls the pack in (no howl clip in the pack: maybe Idle_2 with the head raised), and packs that move
  as one (a leader the rest follow, not only a shared home).
- Pelts, meat and bones to use: leather work, bone crafts, a meat stew in the pot (recipes.toml).
- More rune types (arcane, wind): a glyph each in npc/NpcTypes.h RUNE_GLYPHS (and RUNE_NAMES), no re-import.
- The pack's Fox and Husky as more animals (a fox thief, a sled dog); the Stag, Deer, Horse and others as wildlife.
- Wolves in Vertical Slice 2's forests and hills (roaming is off in the slices; turn it on with `roaming on`, or place
  packs by the map).

## The martial staff and focus (built 2026-12-13: CHANGELOG "Focus for every weapon")

Next, from the Wukong discussion (Eddie wanted the Smash stance first):
- **Pillar stance**: leap up and perch on the planted staff, out of reach of ground attacks, then come down on them
  (new movement, not only attack data; the NinjaJump clips could carry the perch).
- **Thrust stance**: a long jab that pushes them back.
- **Staff spin**: hold light to spin it in front, several hits a second, turning arrows and spells aside.
- **Spells for staves**: Eddie: "we may do something different with spells" (the casting staves of "Staves" below).
- Focus to tune by feel: how fast it builds, what a pip gives, how far a weapon grows (game/Combat.h FOCUS_*).
- Weapons that grow use their model stretched; a glow or particles on a grown weapon would sell it more.
- The other weapons' trees (club, spear, axe, dagger, claws) still want building out like the sword's.

## Vertical Slice 2 (built 2026-12-13: CHANGELOG "Vertical Slice 2")

Next, from Eddie's notes while designing it:
- **The Glimmer portal as an unlock** (Eddie: "I think we'll make the glimmer portal an unlock in the future"); and
  "maybe in the future we might make a way to open a portal from this landmark" (the rare landmark).
- **The rare landmark's boss** (its golden pole and the Flame Tyrant are built: CHANGELOG, 2026-12-19): tune it by
  feel, and what it drops (the Inferno Blade?).
- **Gorges**: where a river would cut deep (the preview's red stretches), the game cuts a gorge with graded walls;
  options discussed: let rivers fall in steps (waterfalls), or let the lakes' levels give a little.
- **Fish-specific bait** and the sea's and rivers' own fish lists for this world (fish.toml).
- **The grass itself glowing** in the Glimmer meadow at night (its flowers do now): a shader change, with its setting.

## The Vertical Slice as a feature-complete demo (DRAFT: Claude, 2026-12-08, for Eddie to edit)

Eddie, 2026-12-04: "rendering and world gen aside, assuming we have a world that renders and travels well, we want
to turn this vertical slice into a feature complete demo. What else do we need to put in". A draft from what was
agreed then and what's in the repo now; nothing here is decided until Eddie says so. Status: **built**, **part**
(something stands in), **to do**.

**The map:** Slice 2 was too big and too much open beach (Eddie, 2026-12-21), so Vertical Slice 3 is built: three
sizes, four windings of the trails, little sand (docs/world/world-generation.md). Decided (Eddie,
2026-12-21): Medium with Winding trails is the default; the other choices stay in the generator. Its trails have
their own enemies, bandits mostly (docs/world/trail-spawns.md); how hard they are waits on Eddie's playthrough.

The run, start to finish: through the gate from the starter island -> the fishing shack (shop, first rod and bait)
-> fish the starter lake -> the road out, the ATV -> the landmarks, any order -> the golden pole and its boss ->
back through the gate, or keep fishing.

**The landmarks** (SliceChart: five, numbered by road distance; stone pillars stand in, CHANGELOG "The Vertical
Slice world")
- **built** The fishing shack (2026-12-08): the shack, a pier and the fisherman, who trades (Tackle & Trade for
  now). To do: his own stock (the slice's loot table only); the fish monsters on the line (built) tuned.
- **built** The ATV park by landmark 1 (a toy, not a race). Later: soft goals (Eddie: not short term).
- **part** The spell shrine: a fountain (Eddie, 2026-12-20). First idea: pick an offering from a random few (a
  spellbook or a weapon), a challenge starts, win and keep it. Step 1 is built (CHANGELOG, 2026-12-20).
  - **Eddie's design:** a remaining landmark is a fountain. Activating it makes a pocket island as the golden poles do,
    with no sky change; the grass in the circle turns a bright green, "like neighborhood grass". Inside, the copy has the
    fountain and 3 doorways with closed doors. Opening one makes it a portal to the next part of the instance and
    locks the other 2. Skybox blocks segment the areas, and they support skies like the red and purple ones.
  - **Agreed (Eddie: "sounds good lets do it"):** landmark 3 (both slices have it), white mist, once a slice. Each door shows its offering, so the door is
    the choice. The next parts are rooms in the same pocket world, far from the island and walled in skybox blocks, each
    with its own sky, reached by the seamless portals there are (world/PortalLinks.h). Winning gives the offering and
    closes the pocket; dying respawns outside, the doors locked as they were.
  - **What's missing:** the doors have no lock (all of them open at once). A won challenge ends the pocket by setting
    its state Done (then the fountain is spent). Skybox blocks are built as the sky wall, showing the world's own sky
    (docs/world/dungeons.md "Skybox blocks": skies as data and a wall showing another sky are still to come).
  - **Built: one door** (Eddie: "let's just do one door for now"): a far island in the same pocket, through a portal, and
    a course of stones climbing back to end over the fountain, with a prize (docs/world/corruption.md "The far island and
    its course").
  - **Built: the second door** (2026-12-21): sky rooms of fights, three waves a room, a prize at the end
    (docs/world/corruption.md "The sky rooms").
  - **Built: the third door** (2026-12-21, Eddie chose a duel): one sky room, one champion (docs/world/corruption.md
    "The duel").
  - **Built: choosing a door** (2026-12-21): each door names its gift, opening one seals the other two, and taking
    the gift wins the pocket and spends the fountain (docs/world/corruption.md "Choosing a door").
  - **Next:** whether the prize lists are the right rewards once played (portals.toml `course_prizes`, `arena_prizes`,
    `duel_prizes`).
  - Check: a play through the sky rooms and the duel (too easy / too hard: portals.toml `arena` waves, npcs.toml
    `fountain_champion`); whether a room's sky
    switching as you step through its arch looks right.
  - Check: a play through the jumps (too easy / too hard: portals.toml `course_*`, PocketCourse.cpp `ask`).
- **built** The miniboss clearing (CHANGELOG, 2026-12-20): the Mushroom King at landmark 4, his prize floating where
  he falls. Check: a fight with him (too hard / too easy, how the moves feel: npcs.toml `[[npc.swings]]`); whether
  Call the Mushnubs is the right prize.
- **built** The bandit tower (CHANGELOG, 2026-12-08): three 20-ft rooms and a roof on landmark 2, a crew of 11 with
  an archer, a brute and the captain, his stash on the roof. Check: a play through it (too hard / too easy: the crew
  list in GameSession::towerPlan, their health in npcs.toml); the stash's loot (bandit_stash) as the slice's reward.
- **part** The golden pole and the corrupted pocket world (Eddie, 2026-12-17; the plan below agreed with Claude).
  Built for single player (CHANGELOG 2026-12-17, docs/world/corruption.md) with the Storm Summoner prototype now in new pockets.
  To do: replace the temporary Hasan preset, design the later phases and summons, tune the spread's
  time and the reds by feel. On servers since 2026-12-18 (CHANGELOG).
  Decided (Eddie, 2026-12-20): nothing gates it, "I want people to be able to go in whatever order they want".
  Still to decide: what winning gives (the end of the demo: a screen,
  credits, a trophy back home).
  - **The pole:** a golden pole on a pedestal at landmark 5, outside the big lake's ring road (in place of its post).
    Interacting with it starts the corruption.
  - **The spread:** chunk by chunk, spiralling out from the pole to a radius of 2 chunks (about 85 ft), each chunk
    is copied and saved into a new instance, the corrupted pocket world. The land's shape stays exactly the same;
    the ground's colours shift to a deep blood red. The sky and the light change the moment it starts. About 5-10 s
    in all, tuned by feel (so a number in data, not code).
  - **The switch:** once the circle is complete, everyone inside it is moved into the pocket world at the same spot.
    The chunks are copies, so it's near seamless. Round the corrupted circle the pocket world generates a floating
    island rim, so the area seems to float in a new dimension.
  - **From outside:** the corrupted chunks are missing, shown as a veil of mist. Walking into it enters the instance.
  - **The fight:** the slice's final boss, in the pocket world. There's no way out until the boss is beaten (or you
    die and respawn somewhere else).
  - **Afterwards:** when the instance's close is triggered (after the boss), players are moved back to the same
    relative position in the slice, again near seamless.
  - Engine notes: the pocket is another instance of the realm (the slice is one too); both worlds line up voxel for
    voxel, so crossing is by a circle on the ground rather than a flat portal; the red is a shader shift, so the
    slice's own chunks are never changed; on a server the server runs the spread and sends it.

**Combat and enemies**
- **built** Enemies (CHANGELOG, 2026-12-20): no roaming; groups placed per trail (trail_spawns.toml, the `trail`
  command), wolves the main enemy. Check: play each trail and tune it (numbers, where, how often they're back).
- **part** More enemies (Eddie, 2026-12-22: "We need more enemy variety"): the moon serpent, the ground viper, the viper swarm and the will-o'-wisps are in (CHANGELOG); the
  viper ball is kept as an alternate, not placed. Suggested next, his
  to pick (the bandits' seven are in, 2026-12-22): a mimic chest, a charging stag or bull,
  a burrower (a chain body), a stone golem.
- **later** The Archer clothes' trousers show through the tunic's hem on some bodies (Eddie, 2026-12-22: "We might have to fix the pants later ... Don't
  worry about it for now").
- **built** Field crafting at the bonfire: the Can Lure from an empty can, fitted to the rod, bites twice as often, worn out after 20 bites; Cut Bait from small fish, rarer fish bite more (CHANGELOG 2026-12-12). Later: fish-specific bait.
- **built** The iron warhammer: two hands, guard-crushing blows, a ground slam; the Bandit Captain fights with it and drops it (CHANGELOG 2026-12-12). Later (Eddie): runes that put an effect on a weapon.
- **built** The Flaming Fist: punches, knees and kicks in the sword's pattern, burning hits; in the Starter Island kit (CHANGELOG 2026-12-12).
- **built** Combos, air combat, mounted combat and ramming, parries (CHANGELOG). Check: tuned against the slice's
  mobs.
- **built** Death (2026-12-16, Eddie's rules: docs/engine/death-and-respawn.md): nothing lost; 30 s when a heal
  (Rekindle) revives you; then pick the last portal, the last bonfire or the last bed (any world, unless its
  instance closed).
  Later: losing something, other ways to revive.

**Loot and money** (Eddie: "this map should have a limited loot table anyways. Not everything")
- **to do** The slice's own loot table (loot.toml): which spells (18 exist), weapons (9 movesets), food and fish
  can drop or be bought here, and nothing else.
- **built** Fish per lake (fish.toml `lakes`), cooking (pots on the starter island and at the Caribbean's Soup Pot, 2026-12-21; none in the slice yet: the shack's?).
- **check** Money in and out: fish sell at the shack; what's worth buying. Eddie (2026-12-21): "I need to review
  economy further before balancing this": wait for him before the slice's loot table, the fisherman's stock or prices.

**Getting a new player through it**
- **to do** A first five minutes. Eddie (2026-12-21): "I want a lot of the player guidance to be based on visual
  information and interactions with in game objects. I do not want info dumps. The portal on the island, trails,
  and bonfires should be intuitive enough." So: what the world shows (the gate, the trails, the bonfires), not text.
- **built** The map (2026-12-08): M, or Map in the inventory / pause menu; you and the landmarks on it, and a Fish
  tab (what bites in each lake). Layers (2026-12-09): places, altitude, biomes, forest, water. Later: only the
  landmarks you've found; zoom; a baked wind layer for worlds that get one.
- **check** Controller from start to finish (menus, the build HUD, dialogue, the MP3 player).

**Ending, saving, settings**
- **part** The ending: built 2026-12-21 (the red fades into midnight, the big lake turns to light, the sea serpent on
  the line: docs/world/corruption.md "The glowing lake"). It leaves the makings of Serpent Stew. Left: its voice (its splashes are in, 2026-12-22), its tuning, and a fight
  on the line (Eddie: "It skips the minigame for now").
- **built** Saving mid-run and coming back (CHANGELOG, 2026-12-09): back inside, where you stood; the instance's
  places, its dead and its clock as they were. Only its clock, closing it, a boss or `finishInstance` end it.
- **built** Settings in a sensible order (2026-12-17: tabs, headings, a help line: docs/engine/settings.md). Card
  reach All as the default is still Eddie's call (HANDOFF).

**Performance (the render / loading agents)**
- **part** Riding at top speed on the 5060 machine: 55 fps, the low-res edge 8-13 chunks ahead (2026-12-07, before
  the quicker meshes and Loading threads: Auto). To check on a laptop (the CPU (low) preset).

## Open issues (tabled by Eddie, 2026-11-21: look at these first)
- **Can't close the portal on a server.** net_test's realm section picks Close at the main gate
  on a server and the crypt closes (with nobody inside; with someone inside it only starts the
  countdown, by design). Checked again 2026-12-17: it passes. If Eddie still sees it, note
  whether someone was in the crypt, and whether he'd just respawned (the client rejoins then).
- **Artifacts spinning the camera near a gate on a server** (Eddie,
  2026-11-21; walking through is fine now). Not looked at. Suspects:
  hidden chunk culling (its answers are a frame late, and a fast turn
  shows sections that were behind you: try Settings > Hidden chunk
  culling Off first), the portal view's opening box / tunnel at the
  camera (`portalview::begin`, the `tunnel` / `justOut` cases), and on
  a server the watched world streaming round the far end.
  (2026-12-23: the hole in the ground round a server's gate is fixed, CHANGELOG; it may have been this.)
- **The canyon village** (island generator, older): check its look in
  game (seed 42, world 5056, 9280); its plaza was a grey disc with a
  river through it. See docs/project/handoff-history.md "In progress when this
  session stopped".
- Interacting with a gate in combat on a server: Eddie saw it fail
  once, then work. Couldn't reproduce here (single player, pad and
  keys, main gate and crypt gate). Watch for it.
- Untested in game: portal views lit by the far world's time of day;
  light from the land on a real GPU (shadow edges, the bias in
  shaders/terrainlight.glsl); render scale Auto's steering; hidden
  chunk culling's one-frame pop-in coming round a hill.

## The main loop: a fishing adventure (Eddie, 2026-11-29: short-term scope change)
"I want our main loop to be a fishing game. We generate our new world. Fight through our
procedurally generated sections to reach an ideal fishing spot ... Portals as a way of accessing
everything." Talked through with Claude 2026-11-29. Decided so far:

### Ship first (Eddie, 2026-11-30)
"We want to ship a working game ASAP." Nothing already built is deleted or rewritten for the new
scope: woodcutting, mining, farming, villages, building, dungeons, the sky islands, spells,
servers all stay as they are (side activities, tools, later content). New work goes to what
the loop needs to be playable end to end. **Items come mainly from fishing and monster drops**
from here on: fish (food, money, the journal), fishing treasure (chests on the fish table, their
loot tables: materials, coins, bait, now and then gear), monster drops (combat materials, coins,
bait). The two feed each other (drops make bait and lures; fish make food for climbs).

### The loop
Hub (safe) > portal > a destination generated fresh each trip > fight up it, past camps > the spot
at the top (its own fish, a rare one or two) > portal home with the catch > sell / cook / trade /
display > better tackle and gear > the next destination. Anything rare sits at the top of a climb
like this. Fish are the goal and what pays for the next trip.

### Destinations: generated, climbed (first: the river valley)
- The valley world type (another agent, 2026-11-29: a large valley, a river flowing down it).
  Fresh generation every trip. Arrive at the bottom, fight up through the woods beside the river,
  the spot at the head of the valley (a high lake, the spring). The first one: short, "not too
  insane", homey.
- Along the way:
  - traders at the start (a trailhead camp);
  - camps up the route to stop and deal with (traders, a cook, someone with a job);
  - placed encounters (a bandit camp in a clearing, wolves on the path) rather than only random
    roaming;
  - fishable river stretches with common fish.
- At the top: the spot (safe once there) and a portal home.
- Bonfires: respawn points. Visiting one (lighting it) makes it where you come back; on death
  you keep your inventory and respawn at the last bonfire visited (the trailhead's, at worst).
  In a generated destination they belong to that trip.

### Hubs: a few kinds, joined by portals
- **The starting hub: a floating island** with a lake, a shack and a portal. Safe, small,
  fishable from minute one (starter fish in its lake). A world type of its own, "Starter Island"
  (Eddie approved the mockup 2026-11-29: canvas "Starter Island map", the top-down map and the
  New World screen with its pixel preview). About 96 x 80 voxels; the seed varies the shape,
  trees and lake; always there: the shack with a dock (pregenerated: no build tool needed for
  now, Eddie), the bonfire at the spawn, the portal circle on a stone rise to the north (River
  Valley lit, empty plinths for later destinations), a build meadow, a lookout, the lake's
  stream falling off the south-east edge. Starting kit for this world type: sword, fishing
  rod, healing spell, Fire Bolt spell, grappling hook. A trophy wall / aquarium later.
  **Built 2026-11-29** (CHANGELOG; about 256 voxels across, not the mockup's 96: 1 voxel = 4 in).
  Still to do: the waterfall itself (the stream ends at the edge), a chest in the home (homegen's
  small single home has one furnishing), starter fish in the lake (fish.toml), the gate to the
  River Valley (it opens the crypt for now), the lookout bench, a spawn facing the lake.
- **A seaside village island:** villagers to talk to and trade with. Sculpted by hand, not
  generated (built in the game's own tools, saved and shipped as a world in data/).
- More hub kinds later. Hubs grow with progress (new NPCs, stock, decorations: ties into the
  village roles work).

### The bank (Eddie, 2026-11-30)
"Player specific banks and bank chests to access them ... the main hub for their stuff that they
don't want to sell and their excess money." Proposed (Claude): each player's own storage plus a
coin balance, kept with the player (the player file; a server's player files), never in a world's
chests, since trip worlds are instances that get deleted. A **bank chest** (structure kind
`bank`) opens it in the chest screen; every one shows the same bank. In the hubs (the starter
home, the seaside village), maybe a valley trailhead camp; not mid-climb. Deposit-all buttons
(fish, loot). **No size limit** (Eddie: "infinite size for everything. I don't want it to be
annoying. I want players to have their collectables"): every item kind is one entry with a count,
however many (counts kept as 64-bit numbers: no practical cap). Only the bank: the carried
inventory keeps its slots and stack sizes (Eddie, 2026-11-30). So the bank screen needs a scrolling list with search, sort and category tabs
(fish, treasure, materials, gear) rather than a grid of slots. Open: one bank per realm (proposed)
or per world; coin items carried for traders, the rest banked.
**Built (2026-11-30, Claude: CHANGELOG)**: game/Market.h `Bank`, the bank chest in the starter home, a two-column
screen with In / Out and bank-the-catch. Still to do: search, sort and category tabs once lists get long; server play.

### Fishing: biome tables and tagged spots (Eddie, 2026-11-30)
One fish table; each entry says where it bites: `biomes`, `water`, `time`, `tags`. Where the bobber
lands is read once (the column's biome, the water kind, the time, tagged blocks a few voxels
round and under it) and the entries that fit are picked by weight. Fish, junk and chests alike.
A **tagged block** (blocks.toml) overrides: entries with its tag take over (the legendary pool at
a valley's top, the village pier, a lure stone a player places). Order: tag, then biome, then
water kind. The journal can show "where it bites" from the same conditions.

### Fish attributes (Eddie, 2026-11-30: "attributes more than elemental ability")
Each fish (fish.toml), proposed: identity (item, name, journal line, family, free tags); where and
when (biomes, water, time, spot tags, later weather; the bait it likes); odds (weight, one rarity
scale shared with chests and drops); size range (each catch rolls one: value, records, trophies,
fights harder); the fight (as now, later a behaviour pattern and stamina); uses (value, the roasted
version, later materials, bait, trophy); progress (legendary, what it unlocks). For shipping:
identity, where/when, rarity, size, fight, value, the roasted version, legendary.

### Food: a temporary stat buff, like Valheim (Eddie, 2026-11-30)
- Base health stays as it is; food adds on top: more max health (and stamina), regen while it
  lasts, fading near the end. **4 food slots**; the same food can't be eaten twice while active.
  A row of food icons with timers by the health bar. Fields: `food = { health, stamina, regen,
  time }` (the farm foods' `heal` reads as regen).
- **built** Resting at a bonfire (2026-12-12): hold E to sit; the Rest menu: roast fish, get up. Later: memorise
  spells there (RestScreen::rows()).
- **Roasting at a bonfire** (and a campfire): the simplest food crafting, "an easy way to get
  food from a menu at a bonfire". Interact: a menu of the raw fish you carry; roast one or all,
  no timing, no burning. Every fish has a roasted version (`roasted_<fish>`, made from fish.toml:
  its id + 100, the fish's icon browned; stats from a `roast` table or its rarity and size), the
  weakest tier of food on purpose.
- Everything else is real recipes later (the hearth, the oven: stews, pies, platters), stronger
  and longer: that's where the stations' placeholder menu becomes crafting.
- **Raw fish is inedible** (Eddie, 2026-11-30): roast it at a bonfire first (the fish items lose
  their `food`; the roasted versions have it).
- **Built 2026-11-30** (CHANGELOG): the food slots, the roasted fish, the roasting menu; the chests
  on the fish table, the lakebed, biome and tag conditions. Still to do: a block with a `fish_tag`
  in a real spot (the valley's top pool), the journal, rarer chests by destination, food icons
  drawn (the squares are the item's colour for now).

### Music: the MP3 player and radios (built 2026-11-30, Claude: CHANGELOG)
Audiobooks (LibriVox shelves) and https built 2026-12-01. Next: a Podcasts menu (Apple's search
API for the feed, subscribe, episodes, resume; no built-in shows unless their makers agree: audio/Rss.h
and the bookmarks already do most of it), more shelves, skip ±30 s in a chapter. Still to do: AAC stations, a "local radio" others on a server hear (the server
relays the stream), the Windows media remote (control Spotify or any player through the OS's media
controls: Eddie and Claude discussed, not asked for yet), an MP3 player model in hand.

### Money
A **coin** item (stackable). Every item has a fixed `value` (items.toml, `default_value = 1`;
Eddie, 2026-11-30: "a default price value in the table. We can create dynamic prices later").
Built: selling at the fish market; the trade menu (buy and sell) at a trade chest (traders.toml); the Caribbean island's seven shops, each buying its own kind of goods (docs/world/economy-hub.md, 2026-12-20). Later: shopkeepers behind the counters, mark-ups / downs,
fish value scaling with size, dynamic prices.

### Registries (draft: formats to settle when building)
- **fish.toml** (exists; extend): where it lives (water kind + destination / spot tags),
  rarity, size range (bigger: worth more, trophies), time of day it bites, bait it likes,
  value, uses (food, ingredient), `legendary = true` (unlocks things). The reel numbers stay.
- **destinations.toml** (new): id, name, theme; world type + its parameters (valley); fresh
  each trip; difficulty; encounter groups and camps along the way; the spots with their fish
  pools; what unlocks it; which hub portal it's reached from.
- **hubs** (new, or in destinations.toml as kind = "hub"): floating island (generated from a
  small fixed recipe), seaside village (a sculpted world save), what's there.
- **tackle**: rods (tier, catch-arc bonus, reel speed, line strength = the biggest fish it
  lands, cast distance) and bait (fish tags it draws, rarity boost) as items with stats.
- **the fish journal** (player save): per fish caught or not, how many, biggest. The
  collection screen, and what unlocks check.
- **coins**: an item; `value` on every item.

### Progression (three tracks)
1. Destinations: each unlocked by the last one's legendary fish or journal milestones.
2. Tackle: better line for bigger fish, bait to target them; bought or made with fish money.
3. Combat gear: from drops and coins, so later climbs stay fair.

### Still to decide
- Prices (later, once there's something to buy).
- Bonfires: per trip only, or also in hubs? Rest at one to heal / restock?
- How the seaside village gets sculpted (in game with build mode, saved as a world).
- Where the build HUD goes in the order now (Eddie's agenda had it next).
- First slice proposed: the floating starter island + one valley trip (trailhead trader, two or
  three fights, a camp, a bonfire, the spot) + coins and selling fish.

### The valley destination: built, what's next (2026-11-29, Claude)
**Reachable now (2026-11-30, Claude)**: the Starter Island's gate opens onto a fresh River Valley (portals.toml
`river_valley`, type valley, 2 hours); the gate home stands by its spawn (CHANGELOG). **The climb built
2026-12-01** (CHANGELOG): four tiers, fish by tier (the golden trout at the headwaters), a bonfire per tier
(dying brings you back to the last one you rested at), camps harder the higher, erosion and gorges. Eddie
decided: no trailhead trader; come and go freely; it expires like a dungeon (2 hours); no boss closes it; the
legendary fish is a trophy for now. Next: try it (does it read as Northeast enough?), camps' loot chests,
tougher monster kinds for the top (only bandits, swordsmen, slimes and the dead for now), a fishing lodge at
the lake (the lookout is there), more to canyon country if it wants it (dry side canyons, arches, caves in the walls, its own monsters).

The Valley world type is built (CHANGELOG): the river valley above, as a New World type for now. The river is the path,
the high lake the spot. To hook it into the loop: generate it fresh from the Starter Island's gate (River Valley),
the trailhead at the gate where you arrive, a portal home at the lake.
- Danger by tier: the chart already has tiers along the river (`Chart::tierAt`, 5 of them, gate to lake); spawn harder
  enemies the further up you are.
- Fish by tier: rarer, bigger fish up the river and in the high lake.
- Landmarks from the lab: a watchtower on a bench; the lookout at the lake (built 2026-12-02) could grow into the
  fishing lodge. Bridges over the river are built (plank footbridges; a ruined one would be a variant).

## Rendering: the look (Eddie, 2026-12-01: "we're getting to a point where we should go over shaders and rendering"; step 1 started)
The world stays voxels, stored and simulated as voxels: everything here is drawing only, and every piece has a
setting that puts back today's simple rendering (for testing: scripts and tests use the simple one).
1. **Smooth ground** (setting `terrain_shape`: 0 blocky, 1 smooth). Ground blocks (blocks.toml `smooth = true`:
   grass, dirt, sand, stone, gravel, snow ...) get a surface-nets skin (world/SurfaceNets.h, already used for the far
   sky islands) in the section mesher; built blocks stay cubes, and the ground meets them. Its own vertex format and
   shader (positions aren't on the grid). Painted textures (Eddie: "a painted texture style is the way to go"),
   triplanar, chosen by slope (grass on the flat, dirt, then rock as it steepens) and blended between materials.
   Collision, mining, the block highlight stay voxels. (Built: the skin, the setting, triplanar from the atlas,
   material blending, plants on the skin. Left: painted textures, flat stretches merged, the far terrain.)
   (Built 2026-12-02: plants lit by the skin's slope under them, Settings > Plants on slopes.)
2. **Characters on the smooth ground**: the ragdoll and the animations (feet) meet the drawn surface, not the
   hitboxes (Eddie: "our ragdoll and animations need to collide with the mesh, but not the hitboxes"). (Built: the
   query smooth::groundHeight, feet planted, ragdolls on it. Left: the feet tilting to the slope; a ragdoll part
   resting on a voxel corner the skin rounds off still sits up to half a voxel above it.) Walking and running look odd now (to look at); the fishing
   cast and reel animations better, and turning the reel in the minigame moves the player (the arm with the wheel).
3. **Water** (built 2026-12-02 as `water = 2`, Waves: grid, waves, reflection, depth, foam, its own pass. Left: floating
   things on the waves; the tabled water bugs are the valley agent's): its own finer surface, height from layered noise
   (lakes calm, rivers along their flow, still at the shore); normals from the waves; then sky reflection (Fresnel),
   colour by depth, see-through shallows, shore foam. Floating things can follow the same waves later. With it: the
   tabled water bugs (floating water, rivers and lakes not meeting).
   (Built 2026-12-02: the shape: resting 0.12 under, levels meeting in slopes, lower shores sloped to, the overlap,
   no cracks. Then the toon layers, Settings > Water look: foam, the shore's line, swash, the sky in it, the glint.
   Left: falls; wet sand behind the swash.)
   Next (Eddie, 2026-12-02: "water needs to slightly overlap over neighboring blocks so we can have little waves on
   shore ... white foamy edges and waves climbing the shore"): the water's top reaching a voxel or so past its edge
   onto the shore, faded where it's over ground; a toon foam line where the water meets anything (from the scene's
   depth behind the water: a crisp white band, broken up by noise), foam round things standing in it too; and swash,
   thin sheets running up the beach and sliding back in time with the waves, leaving a wet darker band on the sand.
   Shape (talked over 2026-12-02): not surface nets (they round a lake's flat top and bulge at its edges); the top
   stays a height field: each corner's height from the water columns round it (a step down between two levels
   becomes a slope: rapids), the resting surface a little under the block's top (about 0.12 voxel; the waves rise
   over it), meeting the smooth ground where they cross (the shoreline's curve for free, with the overlap). Falls
   (water over a drop with air beside it) get their own ribbon: a rounded lip, a sheet down the drop moving with the
   flow, white water and spray at the foot. The waves' height in C++ too (the same function as shaders/waves.glsl)
   for the bobber, swimming, boats and floating things.
   Look (Eddie, 2026-12-02, two Shadertoys: 4sdfz8 for the Wind Waker foam, ltfGD7 for the specular and reflection;
   not opened here: Shadertoy refuses fetches; its code is CC BY-NC-SA unless marked, so ideas only, no code): foam as
   hard-edged shapes (warped noise cut at a threshold, two layers scrolling apart; the wave height pushing it down in
   the troughs, as Eddie says), white on the crests and in the shore band; a sharp sun glint off the wave normals and
   a Fresnel reflection of the painted sky.
4. **Trees** (built 2026-12-02: leaf cards, Settings > Leaves: Cards, and the far forests in the wind. Left: the
   clusters are stand-ins from tools/gen_leaf_cards.py: tune or paint them; needles for pines need a pine leaf
   block; card density as a setting) (Eddie: "the leaves are a bunch of bigger textures with altered normals and sway with our wind"):
   leaves as larger textured cards round the canopy with normals bent outward from its middle (soft, round
   shading), swaying with the wind; and the wind's shake in the far view too (the far terrain's trees move).
   Bark textures built 2026-12-06 (CHANGELOG "Bark textures"). Next for the trunks: light under crowns (trunks there
   are near black, cubes too); a branch blending into the trunk (a collar) if the joins look wrong.
   (Round trunks built 2026-12-04: CHANGELOG "Round trunks". Left: thickness by what a piece carries (the pipe rule),
   roots flaring into the ground, bark texture wrapped along the tube instead of triplanar; leafless trees stay cubes.)
   The plan was (Eddie, 2026-12-02: "we might want a [shading] or netting trick on trees ... render the trunk different as
   well"): round trunks and branches, Settings > Trunks: Cubes / Round. Not surface nets (a one-voxel branch comes out
   lumpy, diagonal steps pinch); a skeleton instead: the tree's log voxels traced into a graph (root at the ground,
   26 neighbours), each piece's thickness from what it carries (the pipe rule: thicker toward the root; a 2 x 2 or 3 x 3
   trunk one wide node), the centre lines smoothed (the twisting trees keep their twist, without the stair steps), then
   swept tubes (6-10 sides by thickness), tapering, bark wrapped round and along them, roots flaring into the smooth
   ground. Logs stay voxels (chopping, collision, light); a chop remeshes the tree. Trees cross sections: trace with a
   wider halo, and each section draws the pieces that start in it. Built logs (planks, a log wall) stay cubes: only
   logs the generator grew (or touching leaves) go round.
5. **The light** (built 2026-12-02: a float scene buffer, a soft highlight shoulder, ambient occlusion on the smooth
   ground, mipmapped textures. Left: true linear lighting and exposure would re-tune every colour, so not done blind;
   occlusion on the cubes).
6. **Shadows** (built 2026-12-02: sun shadows from the world, Settings > Shadows. Left: characters casting, colour
   grading; maybe stronger shadows, now soft like the hills'). (Bloom built 2026-12-02: Settings > Glow.)
7. **Sky** (built 2026-12-02: the painted day, morning and night, Settings > Sky. Left: the space and alien boxes for
   the portal worlds and the sky islands).
8. **Grass** (Eddie, 2026-12-02, after an anime grass tutorial: "We may want to implement something like this. With lod
   so we don't draw everything", "the grass blades shouldn't be drawn under our placed grass"): a field of small blades
   over grass-topped skin, made on the GPU near the camera (none kept in the meshes), thinning with distance and gone
   past a few chunks (the ground's own colour carries it on); none where a plant block already stands (tall grass,
   flowers) or on paths; lit as one soft mass (normals from a smooth noise field over the ground, not each blade's own),
   two greens mixed by noise and the ground's colour at their roots; bending with our wind and darker where bent; no
   shadows cast. Settings > Grass: Off / Short / Full. (Built 2026-12-03: the blades, render/GrassField.h,
   shaders/grass.*; the painted ground, Settings > Ground look, blades in two tones, blue-green areas; placed grass and
   flowers redrawn by the grass shader near the camera, Settings > Plants up close; the Kenney clump cards for the
   middle distance, Settings > Grass far; the far terrain's colours from the palette; blades to 160 voxels in rings, cards to 320.) Next: the clumps as placed
   grass's own art. Left: blades bent away from the player and NPCs as they walk through; the blades' colour from the
   ground's own tint where biomes differ; a third distance ring of cards for Full.
   (Built 2026-12-02: the crowns' soft middles, render/CrownMesher.h, and the cards grouped by facing.)
   Trees, cheaper (Eddie: "some culling and optimizations on trees"): leaf cards only within a few chunks (Soft leaves
   past that, then the far view's), fewer and smaller cards further out, none in the far shadow map; the dark core's
   faces only where a gap shows them; a card-density setting; measure overdraw on a laptop GPU first (F3).
9. **Toon touches** (to try, each with a setting): colour grading (a painted palette per time of day); stronger,
   tinted shadows (blue-ish shade rather than grey).
Alongside: the inline shaders (characters, sky, particles, trails) into shaders/ files (F5 reloads them); the
characters lit the same way as the world.

## The ATV (Eddie, 2026-12-01; steps 1-3 and 5-7 built, CHANGELOG)
Our own ATV with the feel of ATV Offroad Fury 2 (not its code or models: Sony's). Decided: summoned by the
Spectral ATV spell (a starter item for now; shops later); wrecked at 0 health, always summoned at full health;
left stick steers, A gas, stick back + A reverse, LB hop; Elden Ring-style weapons from the saddle; one
trick / emote button; hold D-pad up for the MP3 player's menu (then the full D-pad as normal).
Next, in order:
4. The voxel model polished (dust trail, a spectral shimmer when it appears, suspension visibly working).
5-7. (done: mounted combat and ramming, the trick button, the MP3 player while riding and ATV speakers)
8. Multiplayer: the ATV through the server; others hear its internet station by streaming it themselves.
Open: an ATV item / shop, fuel (no), damage numbers, flipping it back over without the spell.
The ATV park (built 2026-12-04: CHANGELOG "The ATV park"): a play area in the Vertical Slice by landmark 1. Later: soft
goals (Eddie: "leave out soft goals for short term"), more layouts, the park on the New World preview.

## Eddie's list (2026-11-28 / 29): animations, combos, fishing, tools, the build HUD
Talked through with Claude on 2026-11-28 and 29. In order of priority (Eddie, 2026-11-29:
build mode after fishing, "I want a working mini game in the game"):
1. Import the Quaternius Source packs. (done 2026-11-29, CHANGELOG)
2. Fishing, a working mini-game (Eddie: before combat). (done 2026-11-29, CHANGELOG; next for it below)
3. Branching combos with air combat, and the combo display. (done 2026-11-29, CHANGELOG; what's left below)
4. The build HUD (core feature, a big task).
The debug tools when tuning starts.

### Animation packs (Eddie bought both Quaternius Source packs, CC0)
- Uploaded: Universal_Animation_Library_Source_.zip (UAL1: 120 clips, 77 new) and
  Universal_Animation_Library_2_Source_.zip (UAL2: 134 clips, 92 new). Same skeleton as ours.
- Import UAL1.glb / UAL2.glb (no-RM versions, Unreal-Godot folder) with gltf2ozz into
  data/animations/ual1 and ual2, replacing the free sets. No retarget changes. .blend rigs kept
  out of the repo (Eddie's machine) for making our own clips.
- Key new clips: Sword_Light_A-D (+_Rec), Sword_Heavy_A-D (+_Rec), Sword_UpperCut (launcher),
  Sword_Aerial_A/B (+Rec), Sword_Aerial_Combo_Loop, Sword_Aerial_Idle_Loop, Sword_GroundPound,
  LiftAir* (victim juggle: hit L/R, idle, fall, fall loop, impact), KipUp, IdleToLay,
  DoubleJump, Bow_* (aim up/neutral/down, notch, shoot, rapid), Melee_*, 8-way walk (UAL2) and
  jog (UAL1) for lock-on strafing, Dodge_L/R, BackFlip, Hit_Shoulder_L/R, Hit_Stomach,
  Sword_Enter/Exit (draw/sheathe), Spell_Double_*, Fish_*, Mining, Farm_*, climbing, wall run,
  vault, zombie 8-way, female mannequin.
- MoCap Online free pack: tested only, 4 clips, licence forbids redistributing raw data;
  not committed. FBX needs Blender on Eddie's side.
- Smart Poly's "100 FREE Animations" (YouTube, Oct 2026; tabled by Eddie 2026-11-29): a UE 5.8
  project, 105 clips on the UE5 mannequin, captured from plain video with MetaHuman Animator
  (markerless, so expect jitter and foot sliding). Village jobs (blacksmith, bartender, cook,
  farmer, miner, merchant, bard, priest), magic (fireball, shield, staff / wand casts, summon,
  portal opening), survival (chop, mine, eat, drink, harvest, plant, campfire), interaction
  (doors, chests, levers, lifting). No licence stated: ask him about use outside Unreal and a
  public repo before committing any. To use: export .glb from UE (glTF Exporter), gltf2ozz,
  check the rest-pose retarget. The template's Epic mannequin clips are Unreal-only: skip them.

### Combat: branching combos and air combat (done 2026-11-29; still to do)
- Possible: BackFlip as the standing-still backstep (now procedural), JogToFlip from a sprint.
- Done 2026-11-29: air homing, the launch straight up, rising together, the chase jump, button styles.
- Tune by feel (Eddie): the timings, how strong the air homing is (AIR_AIM_*, AIR_HOME_*), the Rising Cut's height against a jump, whether air hits
  connect easily enough, the combo window lengths.
- The other weapons' trees (club, spear, staff, axe) with next_light / next_heavy, and their running heavies
  (run_heavy / run_heavy_charged; the sword's done 2026-11-29).
- Victim: LiftAir_Fall_Impact on landing, KipUp as a quick get-up (a button?).
- Sword_GroundPound for the plunge (no clear strike in the clip; the procedural plunge stays).
- Light_A / Heavy_A: usable if the step is cut short against a close target (they lean past it).

### Combo display (Eddie: "so the player can learn what they are doing")
- Chain so far as button glyphs + current move name, bottom centre, fades after the chain.
- Next-move hints that light up exactly while the cancel window is open (teaches timing).
- Hit counter and call-outs (Launched!, Air x3, Ground Pound, Parried).
- Moves tab on the Character screen: each weapon's tree, plays the move on the preview body. (still to do;
  attacks have `desc` for it)
- Done 2026-11-29: the chain, the move, the lit follow-ups, hits, "Launched!", the setting. Left of centre,
  not bottom centre (the loadout bar is there). More call-outs (Air x3, Parried) still to do.

### Dev tools (later, for tuning)
- Dear ImGui (github.com/ocornut/imgui, MIT; GLFW + OpenGL3 backends) as the debug layer:
  GPU timer graphs (ImPlot), combat tuning sliders saved back to movesets.toml, animation
  scrubbing, NPC / world / server inspectors, console, registry browser. Not for player menus.
- Player menus later: improve our own UI (font with all symbols, layout, scrolling, pad focus)
  or RmlUi. Decide when we know how many screens there are.

### Fishing mini-game (Eddie: Stardew-like feel, not a copy; low focus)
Built 2026-11-29 (CHANGELOG "Fishing"). Still to do: on servers (the server
rolls the catch and gives it); rods and bait as gear (a rod widening the
arc); tells before a dart; a fish log in the Character screen; cooking
fish; selling to villagers and a fisher role with requests; treasure
(bottles with notes, a chest now and then); the bobber drifting with
river flow; the reel clip's look checked in game.
- Cast (hold for distance), wait (nibbles; bobber drifts with flow/wind), bite cue by sound,
  rumble and ripples, one generous press to hook.
- Then a round window opens with the fish swimming in it. DECIDED: an **inertia arc**: the
  left stick steers a highlighted arc that follows with spring inertia; holding reel while the
  fish is inside the arc fills the catch bar, reeling outside drains it, idle drains slightly.
  Full bar = caught, empty = escaped (Fish_Reel_Failed). Eighths kept as an accessibility option.
- Prototype defaults that felt right (widget 2026-11-28): arc 60 deg, inertia 70%, fish speed
  70, dart chance 25%, fill 22%/s, drain 18%/s, start at 30%.
  Presets: calm (arc 70, speed 45, dart 5, fill 26, drain 14), darting (60, 90, 70, 22, 18),
  big (45, 120, 45, 12, 24).
- Tuning per fish in fish.toml: arc width (rods widen, big fish narrow), speed, dart and pause
  chance, edge-hugging, fill/drain; tells (a ripple before a dart); fish that drag the arc;
  phases (tires as the bar fills); size slows the fill. Low-focus setting: wider arc, more fill,
  no idle drain, arc drifts toward the fish.
- Fish as data (where: sea, lake, river, swamp, canyon, sky expanse pools; time, weather,
  rarity, size), junk and treasure, rods and bait, a fish log, cooking / selling / fisher role.
- Bobber: small physics body on the water level, drifting with flow textures and wind; line as
  a sagging curve. Server rolls the fish and timing.

### Build mode usability: the build HUD (decided by Eddie, 2026-11-29; a core feature, must feel good)
Problems Eddie named: not seeing what will happen, moving and placing pieces is hard, tools are
hard to reach inside the hammer menu (all of it is the 4th tab of a full-screen menu). Not the
camera. Palettes stay as they are (swap colours / parts in one press).
- Holding the Builder's Hammer IS build mode (no menu trip); a console command (`build`) opens it
  without the hammer. First or third person as in play; the top-down build camera optional.
- Layout (mockup 2026-11-29):
  - bottom: the tool bar, always on screen: Floor, Room, Wall, Pillar, Door, Window, Roof,
    Stairs, Fence, Paint, Remove (LB / RB switch; number keys on keyboard)
  - above it: the tool's options as pictures (wall straight / 45 / 2-to-1 / curve, door and
    window styles, roof styles, stair shapes, fence styles, paint swatches) (D-pad left / right)
  - right: the tool's sizes (D-pad up / down; right-stick click = next size)
  - top left: the level (G, 1, 2; left-stick click); top right: the palette chip (Y swaps)
  - bottom left: button prompts and a one-line hint for the tool (replaces the long help lines)
- Controller: RT place (tap) / drag (hold); LT grab and edit (move a wall, drag handles: wall
  height arrows, roof peak, frame edges; replaces the crouch / sprint / T tricks); X rotate /
  turn; B undo (hold: leave build mode); Y palette. Remappable inside build mode (the hammer's
  own pad layer, like the Tool / ToolAlt layers).
- Seeing what will happen: a ghost of the piece at the crosshair (blue fits, red with the
  reason), snap points as dots (the one you'd snap to grows), live length / angle / room size
  while dragging, undo and redo (Ctrl+Z / Y on keyboard).
- The plan system underneath stays (BuildPlan.h, PlanManager.h); this is a new interface on it
  plus selection and handles. The hammer menu keeps Pieces / Palettes / Blueprints.

## Build mode: Sims-style building (Eddie, 2026-11-25)
A new tab of the Builder's Hammer ("Build"); every current feature
(pieces, palettes, blueprints, copy) stays as it is. Buildings are kept
as plans (game/BuildPlan.h, world/PlanManager.h): what they're made of,
the voxels made from it, hand edits kept on top, so any part changes
without rebuilding the rest.

**Decided (Eddie, 2026-11-25)**
- Paint objects with the palette: walls have an outside and an inside
  colour (two insides for an inside wall), each side its own.
- A 3 ft grid (9 voxels) for now; may change for some dynamic shapes.
- Walls 3 voxels thick by default (a setting per wall).
- Walls straight, at 45° and at 22.5° (the 2-to-1 on the voxel grid).
- Pillars that overwrite walls (and fill the joins of angled walls).
- Walls snap to parts: wall ends and middles, pillars, foundation edges
  and corners, other buildings, old build pieces.
- Round and curved building: arcs, circles (round rooms and towers),
  round pillars, later cone and dome roofs.
- Wall height and foundation height change without tearing the
  building down; what was done by hand stays.
- Window and door frames of any size anywhere along a wall, then a door
  or window in the frame, or left open.
- Roofs with adjustable peaks like Sims 4.
- A top-down build camera.
- Survival: building costs nothing for now.

**Steps**
1. Plan data, the Build tab, the build camera. (built 2026-11-25)
2. Foundations. (built 2026-11-25: rectangles; round and angled later)
3. Walls and rooms on the grid, inside / outside paint. (built
   2026-11-25: straight, 45° and 2-to-1 walls, rooms, paint, heights)
4. Pillars, snapping to parts. (built 2026-11-25)
5. Curves and circles (arcs with a bend handle, round rooms).
6. Smooth surfaces for angled and curved walls (like the roofs).
7. Frames and openings; doors and windows sized to them. (built
   2026-11-25; doors on straight walls only; arched frames still to come)
8. Roofs with adjustable peaks; round towers' roofs. (built 2026-11-25:
   gable, hip, shed, flat over rectangles; cone roofs with step 5)
9. Floors and stairs (levels stacked). (built 2026-11-25: levels with
   their own wall height, decks, straight / L / U / spiral stairs,
   fences, automatic railings round stairwells and open deck edges)
Also: plans on a server (walls-down in the build camera: built 2026-11-25)
(clients send edits), villages built as plans (editable houses).

## Mushroom Islands: the sky expanse as a journey (Eddie, 2026-11-22)
Planned with Claude on 2026-11-22; this is the plan for "A new world
type: the sky expanse" further down (its building notes still hold;
where they differ, this wins: falling off is death, see below). Built
area by area; each step leaves something playable.

**The end goal.** You arrive by portal (or spawn beside it) on a small
starting island and can see every other floating island in the
distance, the nearest drawing you on. You jump across stepping-stone
islands to the first big island: a bowl ringed with high mountains,
one obvious way in, a bonfire, big glowing mushrooms round a
shimmering lake, a road round the inner rim, ruins: somewhere people
have been. The Mushnubs teach combat. You find a grapple: it pulls
you to tagged grapple-point blocks (in the mushroom trees' branches,
along the rim road) and lunges you at enemies. A flying enemy carries
a grapple point you can swing from. The Mushroom King blocks the way
on; beating him opens the abandoned mine, a tunnel through the
mountains to the next area. Next, a small village island (a portal
instead of a bonfire, a small lake, a few roads): its people are the
only sane ones; everyone else worships a mad wizard. Named NPCs
(unique to that copy of the world), quests, better gear. Then medium
islands to clear, where the Mushroom King is now a common enemy. Then
the giant mushroom: a vast open island crossed on a mount, a city
round the mushroom's base, a holy site to the wizard. Last, the
islands climb until they're level with the mushroom's top, where the
world boss waits: a sorcerer commanding the flying grapple enemies.

**Decided (Eddie, 2026-11-22)**
- The other worlds stay as they are for now. Improvements that are
  for every world (NPCs, weapons, shaders and such) still reach them;
  what's built for the sky world (its generator, the coarse far view,
  its sky) stays in the sky world unless Eddie says otherwise. It's an
  extra area reached through a portal, and may become the starting
  area later: keep it able to be the world a new game begins in.
- Falling off (and any death): you die and return to your spawn
  point; your equipment stays with you. Spawn points: beds, portals,
  bonfires.
- The bowl's miniboss is the Mushroom King, and he blocks the path
  forward: the mine opens when he's beaten.
- The bowl: about 1,000-1,500 voxels across its inner rim, the ring
  along the foot of the mountains before they turn steep.
- The layout is designed, the details come from the seed (Claude's
  proposal): a layout file fixes which islands there are, their order,
  roles and rough places and heights; the seed shapes each one and
  places trees, ruins and enemies. Every copy plays the same journey
  and looks different.
- Height: the world is 1024 voxels tall today; if it stays that way,
  roughly the start and first islands near 400, the giant mushroom's
  top and the summit at 850-950 (see the height cap below).

**Phases**
1. **The bowl island** (the first part to build; steps below).
   **Then: spell groundwork** (built 2026-11-25, CHANGELOG; left: mana,
   staves, enchantments, the skill tree, spell sounds) (Eddie, 2026-11-22; between phase 1 and
   2): `spells.toml` and one working example of every delivery (self,
   touch, cone, projectile, beam, area, wall, rune or trap, summon) and
   every use (tap, cast, charge, channel, toggle), each with its hit
   shape and its cast animation (the pose names in "Spells" below), so
   new spells are data from then on. From here on, each area is built
   with spell progression in mind: what it teaches, drops or unlocks.
2. **The grapple** (built 2026-11-25, CHANGELOG): pull to grapple points,
   swing, lunge at enemies; grapple-point blocks. Left: others' ropes over
   the network, points along the rim road.
3. **Flyers** (built 2026-11-25: the Hywirl): a flying enemy with a
   grapple point to swing from (the monster kit's flying set); flying AI,
   grappling a moving target. Left: it doesn't feel your weight.
4. **The village island**: portal, named NPCs (unique per world
   copy), the wizard lore, gear; quests (new: no quest system yet).
5. **Medium islands**: camps to clear, the Mushroom King common.
6. **The giant mushroom**: the open island, a mount (new), the city
   at its base, the holy site.
7. **The ascent and the summit**: the sorcerer boss and his flyers.

**How the land is made (agreed 2026-11-22)**
- Islands are built from parts, each a 3D shape added or cut with its
  own bounds, so a chunk only looks at the parts reaching it: a body
  (big islands: a top and an underside from height maps, so the bake's
  erosion and lake filling still work and the bowl's lake comes from
  them), arches, floating rings, spires, overhangs (3D shapes with
  noise), caves and the mine (cut out), the giant mushroom (stem and
  cap stamped in). Small islands are a brush: a shape, noise and a
  material recipe; the same brush goes in the world editor, to sculpt
  islands by hand. The look to aim for: Eddie's reference picture of
  giant glowing mushrooms, a rock arch, spires and a glowing lake.
- The height cap: measure the world at 16 sections (2048 voxels)
  before deciding. Empty sections are nearly free in memory; the light
  bake, meshing and saves go section by section, so time is the cost.
- The far view: the whole sky world can be seen from far away as long
  as nothing is in the way. Not prebaked pictures from many angles
  (too much memory, a rebake for every edit, flat). Instead a coarse
  voxel copy of the world, 1 cell per 4 / 8 / 16 / 32 voxels by
  distance, drawn as meshes. It grows `WorldMemory` (lowres.dat, now
  a top surface per column) into 3D cells. Each cell keeps its average
  colour (paint shows from afar), its glow (glowing caps are drawn
  glowing, whatever the time of day) and its light (sky and nearby
  glow, so a grove lights the ground round it at night). Places never
  visited: the generator samples its parts at coarse points, and a
  small light bake on the coarse grid spreads the glow. Visited or
  edited: the chunk's voxels and its light bake are shrunk into the
  cells when it's baked, and saved with the world. `DistantLights`
  keeps drawing glow points on top. Built so it works for any world
  (Eddie, 2026-11-22: "a good improvement for both"): once it works in
  the sky world, try it on the main island as a setting (Far view:
  height map / voxel / auto), the height map kept as the cheaper option.
  For worlds that don't float (Eddie, 2026-11-22): use whichever looks
  better, or the cheaper one on low-end hardware; "auto" picks by the
  graphics preset or the machine (the sky world always needs the voxel
  view; its low setting draws island tops only). There
  the copy keeps only the cells on the surface (cells touching air),
  since the ground is solid all the way down. What it brings there: real
  shapes from afar (buildings, cliffs, overhangs, trees as blobs),
  edits seen from across the island, and lighting: pools of light round
  villages at night, distant shadows that see through arches and under
  overhangs.
- Shaders: everything that draws real blocks (water, glass, roofs,
  plants, grass) works as it is. The coarse view uses the same light,
  sky tint, fog and toon rules, so near and far match, and gives water
  cells a simple sheen. What's built on a height map (terrain shadows,
  the planned wind and snow maps) is wrong under arches and for an
  island below another; the fix later is sun shadows (and per-island
  wind and snow) from the coarse copy. Every new effect, the coarse
  view too, gets a setting back to the plain look; its low setting
  draws only the islands' tops.

**Phase 1 steps** (all built 2026-11-25, CHANGELOG; left over: rest/spawn on servers, a portal from the main world)
0. Measure the world at 16 sections and decide the height cap.
1. World type "Mushroom Islands" on the New World menu and as a
   portal's world: the layout file (`mushroom_islands.toml`) and the
   parts generator (brush islands, the body shape for big ones, a void
   below; arches and rings right after). You spawn by the portal on
   the start island.
2. Seeing them from afar: the coarse voxel far view above (colour,
   glow, light; kept up to date by edits; saved). The biggest new
   system in the phase, and it's needed first: the whole world pulls
   you on by being in sight.
   Built; skinned smooth with surface nets since 2026-11-27 (Settings >
   Sky far shape). Left: closing the thin cracks where two levels of
   detail meet (skirts, or the finer side's border snapped to the
   coarser's).
3. Stepping stones: gaps sized from the player's real jump and ledge
   grab, so every one can be crossed and the next island is in view.
4. The bowl: the mountain ring, the entrance notch, the lake, the
   road round the inner rim, ruins.
5. Glowing mushroom trees (emissive blocks; light at night), with
   grapple-point blocks in their branches, ready for phase 2.
6. Bonfire (rest: heal, set your spawn; beds and portals set spawn
   too), roaming Mushnubs, the Mushroom King at the way on.
7. The abandoned mine: sealed until the King is beaten, then the
   tunnel through the mountains toward the village.

## Eddie's list (2026-11-21): the look of the land, villages, the sky expanse
Talked through at the end of the 2026-11-21 session; not started.
Every visual piece gets a setting back to the plain look. Build order
inside each part as listed.

**Shared world maps and wind** (builds on `render/TerrainLight.h`)
1. One "world maps" shader include (grown from `shaders/terrainlight.glsl`):
   height, sun shadow, wind (later wetness, snow), on fixed texture
   units, bound once a frame. The CPU side split from the GL side so
   the headless server can build the same maps.
2. Terrain wind field: one sweep over the height map toward the wind
   (like the shadow sweep): lee behind ridges, speed-up on crests,
   turned along valleys; gusts as noise moving through it with time.
   Direction and gusts from the seed and the world clock, so every
   client and the server agree. Remade on a thread when the
   prevailing wind turns. (Replaces the roadmap's "lee behind hills".)
3. Everything reads it: plants and grass, leaves, water ripples,
   clouds and cloud shadows (and clouds drawn in the sky), particles;
   physics items (banners, cloth, arrows, loose leaves) from the CPU
   copy, server-side where it affects play.
4. Far-land shaders: grass waves moving with the gusts, darker lee
   side on the canopy bump, morning mist in low ground.

**Smooth terrain and foliage** (one code path: a density field + Surface Nets)
1. Rounded voxel edges in the shader (normals bent near face edges,
   a little contact darkening): cheap, try first.
2. Density field + Surface Nets meshing, shared by the next two.
3. Terrain skin: blocks tagged `smooth` in blocks.toml (grass, dirt,
   sand, stone, snow) meshed as a smooth surface; buildings and
   placed pieces stay crisp voxels (the skin tucks under them).
   Material per vertex, triplanar blending between blocks. The
   character controller walks on the skin's height where the ground
   is smooth; edits stay voxel and remesh the skin. Makes the seam
   to the far terrain nearly vanish.
4. Leaves: the crown's leaf density blurred into a hull (Surface
   Nets), drawn as a dark inner shell; leaf sprites scattered over it
   (hash-placed, tilted along the hull normal, the leaf block's own
   colour), lit as soft clumps, backlit at the edges, swaying with
   the wind map (outer more). Collision, chopping and light keep the
   real leaf voxels. Felled trees (woodcutting props) the same.
   Estimated: about the same triangles, 1.5-3x the pixel cost up
   close (overdraw: alpha-to-coverage, fewer bigger sprites far).
   Measure with F3 against plain cubes on a test tree.
5. Better crowns in the recipes (Decorations.h `clump`): more,
   smaller clumps with gaps, lacy edges. Later: recipes record their
   clumps for exact normals and per-clump colour.
6. Parallax occlusion (with silhouettes) on chosen building materials
   (`parallax = true`, height maps in the resource pack), fading by
   distance.

**Impostors baked from the registry**
- On loading decorations (and F6), render every tree, rock and
  landmark variant offscreen from ~8 sides and above (colour, normal,
  depth), like `buildItemIcons`; cached on disk by the data's hash.
  Lit live, swaying with the wind map; a dither fade at the swap.
- Mid range (~150 vox out) trees become one quad each.
- The far terrain scatters them where the generator puts its trees
  (`treeInCell`): real maples and birches in the distance. Visited
  chunks remember which trees still stand (lowres.dat). Later
  buildings from blueprints, so villages show from afar.

**Villages: more to them** (Eddie: "roles and jobs need work")
- Roles with real jobs (smith at the anvil, farmer in the fields,
  storekeeper trading, guards on rounds), dialogue that does things
  (quests, trade), villages placed by the island generator at its
  sites, lots on slopes, fences, fields, markets, more buildings. See
  "Villagers next" / "Villages next" below.

**A new world type: the sky expanse**
- A floating expanse of fantasy mushroom-covered islands in the sky,
  reached through a portal. Alien, fungal biomes; their resources
  feed magic (new blocks, items, spells).
- A network of portals between the islands, unlocked as the player
  finds them; gate sites placed by the generation rules (like the
  chart's sites; `PortalDirector` gates, `Gate.h`).
- Falling far enough: a seamless teleport back to the top (a
  horizontal portal plane under the world linked to one above it:
  needs "portals on floors and ceilings").
- Notes for building it: the generator needs 3D shapes (an island
  has an underside; `TerrainColumn` is one ground per column), so it
  fills sections from a density (shared with the Surface Nets work);
  the far view needs per-island meshes or impostors instead of the
  height-map `FarTerrain`; the shadow map's top heights already shade
  islands under islands; glowing mushrooms use emissive blocks and
  the distant lights; a sea of cloud below. A persistent world (like
  the main one), not a timed instance: `Worlds` keeps several open.
- The height-map far terrain stays the far view for worlds that
  aren't floating, and a lower-detail option anywhere (Eddie): on the
  sky expanse it draws islands by their tops only (no undersides),
  cheap, for weak machines or the far ring past the island impostors.
- Its own sky (Eddie: "we may have a very different sky for our
  mushroom world"): skies as data, `data/registry/skies.toml`, as
  proposed in docs/world/dungeons.md "Skybox blocks" (colours by time of
  day, suns and moons or none, stars, clouds, fixed time or the day
  cycle, the light it gives); each world names its sky. Everything
  that shows another world draws that world's sky, live (its clock,
  its clouds): portal views (they already take the far world's time
  of day, 2026-11-21) and skybox blocks, so a room in the main world
  or a crypt can open onto the sky expanse's sky and be lit by it.
  Later: a skybox block showing that world's distant islands too
  (their impostors against its sky), a window onto another world.


## Spells: a big selection, built from parts (Eddie, 2026-11-21)
Now: two spells (windburst, ice spike), each a hand-written effect
in `Simulation` picked by name (Simulation.h, `d.effect == ...`);
a spellbook item names a 'cast' attack in movesets.toml. That
doesn't scale to many spells. Plan:
- **Spells as data,** `data/registry/spells.toml`. A spell =
  - delivery: self, touch, cone, projectile (speed, gravity, homing,
    bounces, pierce), beam, area at a point, wall or line, rune or
    trap left on the ground, summon;
  - shape: range, radius, width, duration, count (a fan of three);
  - effects, a list: damage (with a type: fire, frost, shock,
    arcane, against resistances), push and pull, status (burn,
    slow, freeze, poison, stagger, silence), heal, ward or shield,
    light, terrain (freeze water, place ice or stone, burn grass,
    grow plants, break weak blocks), blink or a short portal;
  - triggers: on cast, on hit, on expire, every N seconds; a trigger
    can start another spell, so spells chain (a fireball that
    bursts into sparks; an ice spike that leaves a frozen patch);
  - look and sound: particles (particles.toml), trail, light colour,
    sounds, the cast animation (movesets.toml), the book's model;
  - cost: mana or stamina, cooldown, cast time, channelled or not.
- **The effects are C++ primitives written once** (a damage, a push,
  a status, a block change); spells only combine them. New spells
  need no code. The two spells today become the first entries.
- Spellbooks (items.toml) name a spell id; NPCs use the same spells
  (spellbooks NPCs can use is already on the list); icons drawn
  from the spell's colour and element.
- Simulated in `Simulation` (deterministic), so servers run them and
  other players see the projectiles (already on the list).
- Later: players compose spells from parts they've found (the sky
  expanse's fungal resources as reagents), as a crafting system on
  the same data. A test command to cast any spell by id, and a dev
  showcase of every spell.
- Later (Eddie): spells unlocked through a skill tree instead of
  found as spellbooks; memorized at a table (a station) to equip
  them in the combat slots. Not until combat and skills exist to
  balance the tree against. Keep the slot / equip code independent
  of the book item so the switch is small: a slot holds a spell id,
  whether it came from a book or from memory.

**Spell types, use, animations and tags (Eddie, 2026-11-22)**
Added to the plan above; same data file, `spells.toml`.
- Each spell also says:
  - `school`: fire, frost, shock, arcane, wind, nature (the fungal
    magic of the sky world goes here);
  - `use`, how the button works: tap (instant), cast (a wind-up,
    then it goes), charge (hold to power up, release), channel (hold;
    it drains while held), toggle (an aura on until turned off);
  - `when`, where it can be used: ground, air, sprinting, grappling
    (during a grapple pull; see below), rolling;
  - `hands`: one (the other hand keeps its weapon or shield) or two;
  - `anim`, a cast pose by name, not a clip: push (one hand forward),
    overhead, slam (to the ground), self (to the chest), throw,
    channel (a loop), sweep. `anim_map.toml [casts]` maps each name
    to a clip, so new clips never touch the spells; the Mushroom
    King's Wave / Yes / No clips map to his casts the same way;
  - `tags`: free words for everything else to find spells by
    (fire, projectile, aerial, grapple, melee_rider, npc, healing…).
    Skill-tree nodes, items and enemy resistances refer to tags
    ("+20% to fire", "projectiles pierce once"), never to spell ids.
- Where a spell comes from doesn't matter to the rest: a combat slot
  holds a spell id. Sources: a spellbook (teaches it or is held, as
  now), a skill-tree unlock (later; it adds the id to the spells the
  player knows), a staff, an enchanted weapon. Switching books for a
  skill tree then only changes how ids are learned.
- Staves: a staff names its spells and how it changes them (power,
  cost, range); while it's held, its spells fill the combat slots,
  cast with the staff's own moveset.
- Enchanted weapons: an enchantment names a spell and when it fires:
  on hit, on a heavy, on a kill, on a block, with a chance and a
  cooldown. It's the spells' trigger system ("a trigger can start
  another spell") hung on a weapon, so any spell can ride a sword.
- The grapple (sky world phase 2) and spells: a light attack during a
  grapple pull becomes a lunge strike on arrival (the pull's speed
  adds to its damage and poise); spells whose `when` includes
  grappling can be cast mid-pull (a shockwave as you land, a frost
  burst on the enemy you're pulled to).

## Vehicles (Eddie, 2026-11-21; later down the line)
- Horse-drawn carriages and cars, with physics. Tyre grip by the
  ground's material (grass, gravel road, sand, mud, ice, stone):
  a friction / rolling-resistance table per material (beside
  data/audio/materials.toml, or in blocks.toml).
- Modular, interchangeable parts: chassis, wheels and axles,
  engine or harness, seats, body panels, storage; each a part with
  stats (mass, grip, power, durability), snapped together on a grid
  like the hammer's pieces (game/PieceSpec.h, Blueprint.h). Saved
  as vehicle blueprints.
- Its own builder wand (a vehicle bench or tool, like the Builder's
  Hammer), with the parts' stats shown as you build.
- Physics: a rigid body (the felled tree's shape-matched body,
  physics/RigidVoxelBody.h, is a starting point) with per-wheel ray
  or sphere contacts: suspension, steering, grip from the ground
  under each wheel; collisions with the voxel world; damage to
  parts. Horses as animals pulling through a harness joint (needs
  the second, animal skeleton already planned).
- On a server: the server simulates vehicles; the driver predicts
  their own like their movement; passengers ride on it (positions
  relative to the vehicle). After Open to LAN and the combat review.

## Next, in order (Eddie, 2026-11-20; confirmed 2026-11-21)
Eddie, 2026-11-21: combat next; minor visual issues can wait.
1. **Combat review.** Eddie: "combat still feels a bit off, probably
   because of ragdoll jank". Hit reactions: done (CHANGELOG 2026-11-21).
   Next, the open items under the 2026-11-20 character-action entry in
   CHANGELOG.md (air combos, feints, an aggression budget, recorded hit
   sounds, the exact reaction sent over the network).
   The boss uses player animations for now (fine).
   Do it in the simulation, not the renderer (the ragdoll's target and
   reactions decided by the sim, "Server split" > "Under lag"), so the
   server work after it doesn't redo it.
2. **Servers.** Slices 1-3 done (CHANGELOG: a realm on the dedicated
   server; the gate from the game; seamless gates). Next:
   - Seamless on a server: done (CHANGELOG 2026-11-21; pop-in fixed).
     Near a gate the client meshes two worlds in full (memory, CPU):
     if that drops frames, mesh only what's seen through the opening.
   - The game hosting a realm (single player is a local server: Open
     to LAN uses RealmServer too). Phase 3's chests, parries at the
     defender's time, the ragdoll's target from the simulation and the
     axe swing are done (CHANGELOG 2026-11-21). See "Server split".
   With it, keeping everyone (server and clients) as light as
   possible (Eddie, 2026-11-20):
   - Batching (multi-draw instead of a call per section; 4 texture
     binds per section now). Occlusion culling, render scale, far
     foliage colours, unseen worlds at half rate: done (CHANGELOG
     2026-11-21, second pass).
   - (Done, CHANGELOG 2026-11-21: GPU times on F3, per-direction
     faces, near to far, one draw per body, far bodies without
     outlines, cached uniform locations.)
   - Cave culling: when a section is meshed, record which of its 6
     faces connect through open space; each frame flood out from the
     camera's section through connected faces (Minecraft's approach,
     no GPU queries). Our sections are 128 cubed, too coarse for it to
     drop much: it wants sub-sections (32 cubed), which go with
     batching (one buffer, many small ranges).
   - Portal views of far-off openings at lower resolution, refreshed
     every few frames: needs each view drawn offscreen and pasted in
     (the views are drawn straight into the frame through the
     stencil now); render scale covers them meanwhile.
   (Chunk vertices are already 8 bytes; meshing is greedy.)
   - Light from the land: done (CHANGELOG 2026-11-21). Next for it:
     clouds drawn in the sky to go with the cloud shadows; edits and
     buildings in the height map (from the chunk summaries); a
     world looked into before you've been there has no map yet (lit
     plain).

## Portals, still open (docs/world/dungeons.md step 7)
- **Bug, fix untested in game:** at a grazing angle the far side
  showed in a sliver beside a gate's arch (Eddie's screenshot from the
  crypt, third-person camera). The deep stencil box behind the opening
  now only draws while the camera is passing through the opening
  (`portalview::passingThrough`); couldn't reproduce the sliver here,
  so confirm in game.
- Gun portal flicker: the shallow-box fix may have cured it; unconfirmed.
- Arrows and spells through portals; portals on floors and ceilings;
  portals seen through portals (one level); occlusion culling in
  portal views and batching for chunk draws.
- Far worlds you look into still tick in full (unseen ones step at
  half rate): tick them at 10-20 Hz if frames drop near gates.

## Eddie's list (2026-11-20): worlds, portals and what they open up
Wanted down the road (not started unless marked). Portals first: the
rest builds on seamless portals and several worlds at once.
(Done and in CHANGELOG.md: the portal gun, seamless portals between
worlds, two-sided portals, NPCs crossing. What's left of portals
themselves is under "Portals, still open".)
- **Join portals:** a home island with a portal to every world. Join
  portals may be one way, showing the far side from one wall only; a
  call to make a portal two way.
- **Non-Euclidean dungeons and puzzles:** rooms stitched seamlessly
  between connected layers (same-world portals; tiles whose doors lead
  elsewhere).
- **Level editors in game** for designing those non-Euclidean tiles.
- **Builder's tool marks doors and windows as portals:** a built door
  or window joined to another place, seamless.
- **Interior facades:** a building's windows and doors show (and lead
  into) an interior kept elsewhere, for buildings we don't design
  inside.
- **Corruption events:** a new biome ("hell") takes over part of the
  main world for a while, its chunks swapped for temporary ones; a time
  limit or beating its boss restores the world. Built like an instance
  dungeon laid over the world.
- **Terrain that feels less blocky:** shaders and terrain smoothing.
- **Foundations off the grid:** foundation pieces placed at an angle.

## Server split (planned, agreed 2026-11-16; after icons / gear and combat)
Target: at least 20 players per server for now.

- **Programs.** `voxelrpg_core` (world, simulation, NPCs, registries, physics; no GL), `VoxelRPG-Server` (headless: `VoxelRPG-Server <world> --port N`, server.toml), and the game, which runs the same server in-process on loopback when it loads a world (single player is a local server; opening to LAN opens the port). Transport: ENet.
- **The server owns** block edits and structures, inventories / containers / loot rolls, applied damage and health, NPC brains (unless handed to a client), spawners, reputation, saves.
- **Clients do the heavy lifting** wherever the result can be checked: rendering, meshing, render lighting, far terrain, animation, ragdoll visuals (client only); chunk generation (same from the seed: the server sends only edits); the terrain bake, low-res summaries and light levels (made by clients, ideally on their GPUs, and sent up); their own movement and pose (predicted); their own weapon hits (reported, checked for plausibility: distance, hit window, stamina, line of sight); NPCs near only one player (handed to that client, taken back when someone else comes near).
- **Trust tags per connection.**
  - full (host, LAN friends): their movement and hits stand; can run handed-over NPCs; uploads accepted.
  - standard: predicted movement, hits checked. Uploaded files (bakes) all get format checks (header, size, value ranges, hash); on top of that the server re-does a RANDOM batch every few batches and compares. The client can't tell which batches are audited, so slipping bad data in on purpose is a gamble; the server does a fraction of the work. A failed audit demotes the connection to thin and drops (or re-checks) everything it sent since its last good audit, so each file keeps where it came from. The audit rate can start high for a new connection and fall as it builds a record; occasionally giving the same batch to two clients is a free check.
  - thin / insecure: the server does the maths for them (movement, hits) and can send chunk data instead of having them generate it. Set by config, chosen by a weak client, or forced on a connection that fails checks.
- **GPU bakes.** The erosion and light bakes are CPU code today: they need compute-shader ports, with results rounded (quantized) so different GPUs agree. A server with no GPU keeps the CPU path as its fallback (slow, cached).
- **Saving safely.** A running server never overwrites the world's files: changes go to modified copies (a staging set beside the committed files). They replace the real files only on an intentional shutdown with save, or a forced save, and then atomically (write all, mark the set complete, swap; a crash mid-swap finishes or rolls back on the next start). A hostile session or a crash leaves the last committed world untouched. Keep a few committed generations as backups. Autosave writes checkpoints into the staging set, not the committed files.
- **Phases.** (1, done) core and server targets, the server loading a world headless; (2, done) the networking core; (3, done but Open to LAN from a single-player world: ENet, the server serving players, Join Server, chests, parries at the defender's time, the ragdoll's target from the simulation, the axe swing seen by others) the game on its in-process server (intents in, snapshots and events out); (3) the axe swing and block editing as requests; (4) ENet: joining, chunk edits, entity snapshots, staged saves; (5) trust tags, NPC hand-over, uploads with random audits, GPU bake ports.
- **Under lag** (combat review, 2026-11-16): keep about half a second of pose history (BodyPoses as a ring buffer) and check a hit against where the target was when the attacker saw it (lag compensation; it also makes checking a client's reported hit cheap). Inputs carry the client's tick, and a parry is judged at the time the defender pressed guard. The server owns ragdolls (the ragdoll's target pose moves out of the renderer). Hit-stop becomes a client prediction. The in-process server gets an artificial lag setting (0-300 ms) to tune parries and hits on one machine. These go in phase 2.
- **Downloads** (Eddie): one build makes VoxelRPG (with its single-player server) and VoxelRPG-Server; a packaging step makes zips friends can download and run. Phase 5.

## Terrain (planned)
- **Ideas from Rune Skovbo Johansen's blog** (Eddie, 2026-12-01; aim: no "wide as an ocean, shallow as a puddle" land).
  Built for the valley (2026-12-01/02, CHANGELOG): one owner for water, the erosion filter (worldgen/ErosionFilter.h),
  planned sites and trails (natural paths). Eddie: "we are not making a game of the same scope" (finite worlds), so
  no LayerProcGen framework. Still open from them:
  - The **island** world: its water is still its own (the valley's one-owner pass is in ValleyChart.h), and the
    erosion filter could go on it too (IslandGenerator columns; fade target from its rivers and coasts).
  - **Village roads** by natural paths (game/RoadVillage.h lays them straight now).
  - Reach declared once per feature (trees' maxTreeRadius, decor's "+ 40 for meadows", the smooth ground's 3, the
    valley's TRAIL_REACH and site margins) and checked in debug: only if something reaches too far again.
  - A middle tile layer: only if something needs a neighbourhood the per-column functions can't give.
- Rock formations from structure files, so they can be designed in game (now generated from noise)
- Plants that need new block art: reeds, tall grass, flowers, mushrooms, ferns
- Waterfalls with falling-water blocks once water can flow

## Biomes (planned)
- Lily pads as flat pictures on the water instead of one-voxel slabs; more sprite art (mushrooms, heather)
- Kelp and seagrass under the sea (needs plants that keep their water)
- More tree kinds per biome, loaded from structure files
- Move the biome table to a data file (biomes.toml) so it can be tuned without recompiling
- Saved World Settings presets; per-biome sliders for relief and tree density
- Underground: layers and ores by biome, real caves under the cave sites
- The old pass-by-pass chart (IslandChart.h generateIsland) is unused now; remove it once the collapse is settled

## Up next

- Chests and containers next: other sizes (small crate, iron chest), a lid that opens, locks and keys, stashes placed in camps and villages, a pack on the player's back (travel_pack: more slots), NPCs using what's in their pack (equip the armour they carry; drop the weapon in hand into the pack when they die), item stands and dropped-item containers for dev world showcases, a `model = "wooden_chest"` key so variants don't copy the layers, and keeping bodies (with what's on them) across saves
- Inventory next: dropping items into the world, ring and amulet items, what off-hand items do (shield blocks, torch light), sorting, a real menu in the left window (crafting, a chest, trade); the world doesn't run while the inventory is open (like the build menu), which multiplayer will need to change
- Dev worlds next: item stands that show the item itself, NPC showcases (a spawner or command that stands one of each type in a row, frozen until poked); a starter Arena dev world; Save as dev world from a running world; delete / rename worlds from Load World
- Spawners next: conditions (night only, a reputation, a quest), waves, spawners that can be destroyed (health like trees), a test-arena preset on flat worlds; and other uses for spawner-like structures (Eddie: "we may use them for something else")
- Easier ways to start fights for testing, on a flat world (Eddie: "worth keeping in mind"; spawners are done): placed NPC spawners (a block or structure that spawns a type, with a count, radius and respawn time), a dev test-arena world type with spawners and dummies ready, and/or command blocks that run console commands (spawn, despawn, smite) when used or powered
- Review scale and building in the taller world
- Check lower-end hardware: lower the default chunk / render distance only if it struggles

## Eddie's list (2026-11-18)
Ordered roughly by when; see the notes under each.

**Fix soon (small, felt every session)**

**Movement**

**Combat**
- Spells next: aiming up and down (the camera's pitch in the intent), (mana: built 2026-12-13; still to tune: costs against 1/s regen, mana potions, gear or skills that raise max mana or regen), more spells (a fire bolt that lights things, a ward), spellbooks NPCs can use
- Combat layout, next steps: a second sword's own off-hand attack (the shield is done), what charms do (and the first charms), more spells
- Pickaxe and block breaking feel slow to respond: revisit with destructive weapons (pickaxe is being phased out)

**Talk**
- Audio is good for now (Eddie, 2026-11-19): a base that makes sound for anything at once; more gameplay first, then judge it. Weapon swings (and likely hits) need a different solution than the synthesized noise sweep: recorded or layered samples per weapon, keyed to the swing's speed and the moveset.
- Talk and audio next (the first pass is done, see Recently done): sound around corners (a flood of the open air from the sound, so a voice in the next room comes from the doorway), the room's echo from what it's made of (materials.toml echo), wind carrying sound downwind, NPC hearing on the same paths (a fight two rooms away draws them; sneaking is quieter), real recordings in place of any synthesized effect, dialogue boxes that speak their text with the voice and mouth, typed chat spoken the same way, music
- Dialogue boxes with mumble speech and mouth sync, also for typed chat; dialogue imported from text files. Synth stays useful even if voices come later

**Rendering** (Eddie, 2026-11-18)
- Every new shader effect gets a toggle back to the plain look: voxels, or for grass simple billboards. For performance, and because building is easier against plain voxels
- Grass and foliage (done for plants: offsets and bent normals). Next: leaves the same way instead of cubes, with the cubes kept as the plain option
- Wind (first pass done, see Recently done: sky light, canopy and height decide where it's felt). Next: leaves swaying with it, a lee behind hills measured from the terrain (upwind height) instead of only the sky light, weather (calm days, storms)
- Water (first pass done: rivers flow along the generator's rivers). Next: slopes in the surface itself (the stepped river surfaces drawn as one sloping sheet), foam at falls and banks, flow for water a player pours (no flow yet)

**Later: identity and history** (Eddie, 2026-11-19; not until there are secure identities)
- Identity tags on what players make: who placed each structure, who crafted each weapon. Weapons carrying a history of their improvements and the people who crafted and improved them (fun to find an old blade with a story). Needs accounts that can't be faked first (the server's names are only typed in today)

**Outside the game**
- GitHub repo: a README (what the game is, screenshots, how to build and run, controls, the layout, state of the project) and the About box (description, topics). No README exists yet
- Hosting: immortal2022.com for now, for servers first (a DNS name for the server address), a dev site later; the repo covers updates until then
- Browser client (low priority): a WebGL/WebGPU build of the least-permission client, lower rendering cost, same protocol and version, joining the same servers

## Characters (planned)
- Edge lines will most likely settle on solid black; the Off / echo / tinted options stay for testing until then
- Polish the eye styles further (the art is in `data/resourcepacks/<pack>/characters/face_*.png`)
- Hitboxes that follow the body type (collision stays the same 17-voxel capsule for everyone)
- First-person arms holding the current tool
- Hair styles and extras as voxel files, so they can be designed in game or generated
- `.vox` (MagicaVoxel) import for hair, outfits and story characters' heads
- Keyframed animations to replace the code-driven ones where needed
- Ragdoll: a real get-up animation (now the body blends from lying to standing over 0.8 s); hard landings and falls as hits; self-collision between limbs; a ragdoll that tumbles on a plunge slam
- Worn gear next: more shapes (hoods, robes, shields on the back), gear on the character creator preview, worn gear on limb hit boxes and as armour against damage, NPCs putting on gear they carry; encumbrance (carried weight slowing movement) if wanted
- Combat next: NPCs that parry (and use the new weapons: a spearman type), backstabs, two-handed grips for the spear and staff (the off hand on the shaft, carried pointing ahead in the stance), damage types against resistances, hit and block sounds and sparks, archers (a 'ring' slot at range)
- Animation clips, next: clips for backstep and air dodge; check hand and weapon angles across the sword clips; a shield model for the shield clips; a longer blend into attacks (the 0.06 s blend whips the blade across before the wind-up)
- Outline effects next: a real hold-to-charge heavy (the 'charge' glow now shows the wind-up), more triggers (poise break, i-frames, low health, a status like poison, the lock-on target, an NPC about to notice you), per-faction or per-NPC glow colours, a pulse in the echo's offset while glowing
- Hits next: blade against blade (parries, a guard that blocks with the weapon instead of a facing cone), damage by limb (head, arms, legs), NPCs choosing to swing from their real blade reach (moveset reach 10 vs ~16 measured for light 1), the axe swing moved into the simulation, the ragdoll's target set by the simulation (now the renderer sets it)
- Multiplayer next: falling logs and dropped items seen by clients (on a server the wood goes straight to the player), the dig timer checked by the server (now the client says when a block is dug); entity ids stable across saves and machines (now a counter)
- NPCs next: real menus (dialogue, trade) behind the 'unavailable' state, loot tables for the review, NPC texture sets (presets' texture_set, e.g. undead) drawn by the renderer, a second skeleton for animals, patrol routes placed with a dev tool, opportunistic NPCs picking on fleeing ones, morale
- Woodcutting: chop sounds and a little tree shake on hits; stamina; stumps that can be dug out; saplings or sticks from the leaves; other tools digging a log voxel by voxel skip its wood count; falling trees only move while a body is in the world (not in Spectator); logs float in water later; axe tiers (stone, bronze) with their own power
- Offer the character creator when a new world starts

## Resources and building direction (Eddie, 2026-11-16)
- Leaning away from players mining and placing single voxels. Building goes through the Builder's Hammer and structures (foundations first)
- Pickaxes extract ore from tagged resource veins: a vein is a structure spawned in the world like a tree (structures.toml kind "vein", a voxel model with a resource, health and yield), worn down by pickaxe hits and dropping ore, as trees drop wood. Pickaxe cube-breaking becomes less important (may go entirely, or stay a dev / Test Play tool)
- Open: whether Survival keeps any voxel breaking or placing (dirt and stone for terraforming, or not at all), and where stone for foundations comes from (stone veins / quarry outcrops)
- Building next (2026-11-18 list): a flatten brush as a dev tool item (the hoe is done); real station menus once crafting exists; hip roofs, ridge caps and roof corners; a bell tower for the church; stairs any length; furniture woods from the palette; inner walls snapping across a floor (not only its edges); blueprints placeable by players for a cost (huts, tents); chest loot-table swap per blueprint in the style menu is done, per-chest choice later; a blueprint editor (rename, tags, front) in game
- Spawning next (Eddie, 2026-11-19, roaming first): fixed places from world generation (bandit camps, graves, slime pools at the island's sites, cleared and coming back after a while); raids on villages now there are guards; difficulty that follows the player (gear, level) as well as distance; new creatures (wolves, slimes that split)
- Villages, known: about one building in twelve doesn't go up ("Stone Foundation: blocked" in the log); a door that opens or shuts relights the chunks round it (a hitch on slow machines when villagers come and go: doors may need to be props, not voxels); building a site's village takes a moment the first time you come near
- Villagers next: real dialogue (choices that do something: quests, trade), a spearman type for the guards; a villager in a fight it can't run from; work that does something (the smith at the anvil with a hammer swing, the storekeeper trading); villagers carrying a lantern at night; the network doesn't send `lying` yet (other players see a sleeper standing in the bed)
- Villages, new generator (Eddie, 2026-11-27; prototyped in the Village Road Lab and Home Plan Lab artifacts): landmarks first (square, church, smithy, fishery, tavern, mill, gates), then main roads on the chunk grid as 8-direction tiles (straight, 45, 90, T, crossroads; no crossing diagonals; the height between chunks within a max climb), laid as trunk paths and then filled by a collapse, painted to follow the ground inside each tile; alleys a later pass. Homes: generated as build plans (done: game/HomeGen.h, `home`). Built as `village2` (game/RoadVillage.h, 2026-11-27); next: villagers living in them (then farmers, the baker and the innkeeper acting out the daily work that's done on paper now: world/VillageEconomy.h), bartering with villagers (Eddie: "bartering for some kind of resource will likely be the main way"), fields along the gate roads, alleys to the back lots (fillBlocks), more than one home on wide plots, gardens and fences in the yards, bridges
- Villages next: smart road tools (curves, junctions, a road the player draws); villages placed by the island generator at its settlement sites; lots that follow slopes (terraces, stilts) instead of skipping them; fences and gardens round homes, fields, a market; more buildings (tavern, farmhouse, mill)
- A simpler start world: partly done (New World → Flat → Village builds one ahead of you); still to do: a gentle-hills world type, and making it the default for testing

## Tools (planned)
- (Pickaxe cube sizes and dig times: on hold, see Resources and building direction above)
- Shovels and axes with their own cube or shape behaviour

## Known gaps
- Five tests fail on master (HANDOFF.md "Testing here": blueprint, hit, impostor, smooth, villager), all from before 2026-12-16
- Caves are only pits at cave cells
- Water and lava don't spread: rivers only look like they run (the chunk shader moves the surface along the generator's flow); water or lava a player places stays where it's put
- Island villages are built at the generator's sites (`GameSession::tickVillages`), but the canyon village's plaza still needs a look (see Open issues)
- Distant terrain shows player edits only for chunks that have been loaded at least once (remembered in lowres.dat)
- No real-time shadows from buildings, trees or bodies: shading is baked sky light, sun facing and the coarse terrain shadows (hills shade, houses don't)
- Light bake is 50–110 ms per column on one worker; fine for streaming, could be trimmed
- Canyon rivers fill the whole floor in the deepest gorges; a dry gravel strip beside the water would read better
- Side canyons (shorter branches joining the main ones) not done yet
- A few short ramps remain where two rivers' banks meet (each bank follows its nearest river)
- A sprite plant standing across a section boundary (every 128 voxels up) draws only its lower part

## Lighting ideas (later)
- Sun light from the terrain map by time of day (Eddie, 2026-11-20;
  client only, each with a Settings toggle back to plain):
  - Smooth normals from the height map: shading by the sun's angle
    across rolling ground instead of per block face (near chunks
    blended with the face normal; far terrain fully). Goes with
    "terrain that feels less blocky".
  - Horizon map: per column (in the lowres summaries), how high the
    land rises toward 8-16 compass directions; the sun is hidden when
    it's below that. Mountains shade valleys at dawn and dusk, any
    time of day, one texture read; re-made only where edits change
    heights.
  - Ray march a low-res height texture toward the sun in the shader:
    the same without the bake, more cost per pixel.
  - Shadow map (near, cascades) for buildings, trees and characters:
    the real thing up close, the costly one; the horizon map covers
    the distance.
  - Cloud shadows drifting with the wind (render/Wind.h): cheap mood.
- Sun shadows (shadow map) for near terrain
- Light-aware water and glass (tinted light through coloured glass)
- Flicker for torches and fire

## Cutscenes and video recording (**Tabled** by Eddie, 2026-12-20: "important for scripted cutscenes and commercials in the future")

Order to build it in (Claude):

1. **Recorder.** Frames at a fixed rate however slow the scene is, with the sound mixed in step and the HUD hidden.
   Start from the F2 screenshot (app/Screenshot.h) and the test scripts (`VOXELRPG_SCRIPT`). An MP4 needs ffmpeg, which
   isn't on Eddie's PC; without it, frames and a sound file.
2. **Scene files**, as data: a timeline of camera moves and cuts, actors walking to marks, animations, lines spoken
   (audio/Voice.h), effects, captions and fades. The same files play in game as cutscenes.
3. **What a scene needs:** acting clips (the ones we have are mostly fighting), props, costumes.

First use in mind: a short parody commercial, a break-in at a streamer's house, an arrest, then "get your DIY security
system here" over a security panel placed in first-person build mode. Claude suggests made-up characters, not real people.

## Chunk rendering optimizations (Partly done; rest tabled)
Done: per-column low-res summaries (top height + top block every 4 voxels) and remembered lights, kept in `lowres.dat`, drawn by the far terrain. Still tabled: generator far-cache and low-poly tree models.

Ideas for drawing more of the world, faster, and keeping the far view
true to player edits.

- **Saved chunks first, generator as the fallback.** The far view
  draws each chunk from the best data it has, in order: the chunk's
  own stored low-res copy (saved or loaded chunks) → a cached
  generator sample → the generator itself. Anything ungenerated still
  renders; anything generated or edited renders from its real data,
  so all changes show in the distance.
- **Low-res copy stored in saved chunks.** When a chunk is saved,
  also store a pre-packed downsampled copy of it (4× and/or 8×,
  majority-vote voxels, a few KB compressed) in the chunk file's
  reserved `extDataOffset` block, plus a surface summary (height and
  top-block colour every 4 voxels, coarser levels pre-built). The
  far view greedy-meshes the low-res copy, so terrain edits,
  buildings, felled trees and overhangs all show as they really are.
- **Per-world summary index.** One file holding every saved chunk's
  low-res data, read in one go at world load instead of opening each
  chunk file.
- **Generator far-cache.** On first open, worker threads sample the
  whole world at 8-voxel spacing and save it (~10 MB for a medium
  island) so later loads show the whole island instantly. Stamped
  with a generator version so it rebuilds when generation changes.
- **Live updates.** Editing a loaded chunk rebuilds its in-memory
  low-res copy right away and refreshes the far region holding it,
  without waiting for a save.
- **Low-poly tree models from the structure registry — for land
  with no chunk data.** Generated-only land still needs canopies.
  Each tree type in the structure registry (`structures.toml`) gets
  small LOD meshes made by downsampling its voxel shape 4× / 8× and
  greedy-meshing it, built once at load. Natural trees on untouched
  land (positions and types known from the seed via `treeInCell`) are
  drawn as instances of those meshes per far region. Any tree type
  added to the registry gets far models automatically. Replaces the
  far terrain's fake raised canopy. Chunks with stored data don't
  need this; their trees are already in the low-res copy.
- **Sprite impostors** built 2026-12-07 (CHANGELOG "Far trees as pictures": every far tree a card from its baked
  views). Left: sway them with the far wind; picture cards for decorations' large shapes (fallen logs, landmarks).
- **Distance tiers.** Full voxels (≤ MESH_DISTANCE) → low-res chunk
  copies / generator terrain with tree models → canopy colour or
  sprites at the far end.
- **Smaller saved chunks.** Store all-air and single-block sections
  as a marker instead of LZ4 of 4 MB (edited columns are ~300 KB now).
- **Streamer bookkeeping.** Per-frame loops over every column slot are
  fine at 128 × 128 chunks; switch to an active list if worlds grow.

## Packaging and downloads (added with server phase 3)

- `build.bat` builds game + server (Release); `build.bat tests` builds the tests too. `package.bat` builds, then runs
  `cmake -P tools/package.cmake`, which writes `dist/VoxelRPG-Client.zip` (game, data/, shaders/,
  README) and `dist/VoxelRPG-Server.zip` (server, data/ without controls and resource packs,
  Start-Server.bat, README). Both carry `version.txt` (build time + `net::VERSION`).
  The texts and start scripts packed in are in `tools/dist/`. `dist/` and `server.toml` are ignored by git.
- The zips go on GitHub as a Release (steps in `BUILDING.txt`, which is Eddie's command reference).
- The server makes its world when it's missing: `server.toml` `new_world = flat | classic | island | none`
  and `new_world_seed`. So the server zip runs on a machine with no game.
- Not done: a GitHub Actions workflow that builds on Windows and attaches the zips to a release
  (offered; nothing to test it with here), a real installer, code signing (friends see SmartScreen
  once: More info -> Run anyway).
