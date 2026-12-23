# VoxelRPG Changelog

What's been built, newest first. Moved out of ROADMAP.md on 2026-11-20;
add an entry here when a piece of work is finished (date, what changed
for the player, where it lives in the code, its test), and take it off
the roadmap.

- 2026-12-23 (Claude) — Every building material is our own (Eddie: "We need the textures. I thought we made new ones because of the sunichawa issue";
  "we want greyscale or rgb so we can assign color and reuse textures"). 16 of the hammer's materials still needed Sunichawa's pack, which can't be in git,
  so wherever it was missing they drew as plain tiles. New patterns drawn in code: brick, ashlar, blocks, rubble, fieldstone, cobbles,
  setts, herringbone, shingles. Each is a colourless mask (light, joint, which piece, height) and detailed.toml gives its colours, so one brick is red,
  brown, dark and cream; F7 reloads them. Real heights for Surface depth. The pack isn't read any more. render/BuildingPatterns.h,
  docs/rendering/building-materials.md (new). Test: `flat_test` (`DETAIL_SHEET=<file.ppm>` draws them all).
- 2026-12-23 (Claude) — The downloads made ready for v0.2 (Eddie: "Any last details before v0.2"). The client zip had no painted skies, both zips carried
  the sound pack we may not pass on, and version.txt gave the network version as 32 whatever it was. All fixed; the zips now hold the libraries' licences,
  version.txt has the game's version and commit, packaging warns about uncommitted changes, and Linux zips have names of their own. The testers' README
  is up to date. tools/package.cmake, tools/dist/README-Client.txt, BUILDING.txt "MAKE THE DOWNLOADS FOR FRIENDS".
- 2026-12-23 (Claude) — A character's gates list only home, the Caribbean, Vertical Slice 3 and servers (Eddie: "Let's refine the portal registry a bit").
  World Generator worlds keep the whole list, and so does the console (`portal open <id>`). portals.toml `character = true`,
  `PortalDirector::offered`; docs/engine/characters.md "Where a character's gates go". Test: `character_test`.
- 2026-12-23 (Claude) — Rivers join their lakes in Vertical Slices 2 and 3 (Eddie, with a picture: "Noticed an issue with the river continuity"). Most
  started about 10 voxels under the lake they came from, and some behind a bank of sand. They flow out at the lake's own level now, run on into open
  water at both ends, and no longer stand above low ground beside them. The map preview (tools/vertical_slice2_map.html) has the same rule. Worlds already
  made get the new rivers too, but for chunks somebody had changed. Network version 28: update every machine. `SliceGenerator::riversIn`, `column2`,
  SliceChart2.cpp; docs/world/world-generation.md "Where rivers meet lakes". Test: `slice3_test`.
- 2026-12-23 (Claude) — The start menu: quitting before the scene behind it had loaded was taken for a crash, and the next start showed a new island
  instead of your last character (seen in Eddie's laptop log). main.cpp `closeTitle`.
- 2026-12-23 (Claude) — The first LAN game's bugs, from Eddie's two laptops ("multiplayer is having a few bugs"): (1) a hole in the ground round a gate after
  going far away and back, or straight after joining: a column the server has changed is sent once, and the game threw its copy away (or a blank made for it
  landed on top); it's kept now, and blanks are dropped. (2) Walking through a gate and being thrown back to it 3 s later: the game was through and the
  server's body a hair short, with nothing more coming to move it; the game says so now (`Msg::Crossed`) and the server takes it through. Steps that arrived
  late are no longer walked again the next time you come back (a jerk by the gate). (3) Closing LAN seemed to lock the game up on Linux: the server had saved
  but its program couldn't end; it leaves at once now, and the game stops waiting 3 s after the save. (4) An old save with enemies on had them on the starter
  island once opened to LAN. Network version 27: update every machine. docs/engine/multiplayer.md "The ground", "Through a gate". Tests: `net_test`, `lan_test`.
- 2026-12-23 (Claude) — Your world behind the start menu (Eddie: "the last characters last opened world should be opened behind the start menu"): your
  last character sitting by their bonfire, and choosing them is only the menu going away. The cursor on somebody else shows them there; the creator
  works in the scene; the very first start makes an island whoever you make then has. Characters always wake by a bonfire now, the last they
  rested at in that world. A bonfire on the Caribbean's beach. A save that can't be read is left alone. Settings > Game > Start menu: Plain for none of it.
  game/Wake, main.cpp `Title`; docs/engine/characters.md. Test: `wake_test`.
- 2026-12-23 (Claude) — Open to LAN (Eddie: "Yes let's do open to LAN"). The pause menu hosts the world you're playing: saved, run by the server in
  the background, and you back in where you stood, with an address for friends. Close LAN, or quitting, saves and stops it; so does a crash.
  server/LanHost, app/ChildProcess, net/LanAddress, `VoxelRPG-Server --lan`; docs/engine/multiplayer.md "Open to LAN". Test: `lan_test`.
  Fixed on the way, for every server: gates to trip worlds (Slice 3, the Caribbean) never opened through; buildings' plans never reached the game, so
  house roofs were drawn wrong and the Build tab couldn't see them; a friend's own character was swapped for the server's old copy when they came back
  inside an instance; a stopping server's goodbye didn't arrive, so everyone waited for a time-out.
- 2026-12-23 (Claude) — A simpler start menu (Eddie: "There should be 3 options on the menu, choose character, world generator, and quit"). Choose
  Character has the last played at the top, New Character, then the rest; a click plays. New Character goes straight to the creator, where a Name tab
  comes first (with Suggest, for a controller). World Generator has New World, Load World and Join Server, played by the world's own character or one
  of yours. Esc goes back a page instead of closing the game. ui/MainMenuScreen, ui/CharacterScreen `beginNew`, game/Characters.h `byRecent`;
  docs/engine/characters.md. Test: `character_test`.
- 2026-12-22 (Claude) — Every enemy in the vertical slices drops coins (Eddie: "Let's do the coin for all the enemy types in the vertical slice"), priced
  as fish: 2 to 4 the weakest, 6 to 10 most, 15 to 25 the toughest, 50 to 70 a boss. They jump out, glint and slide to you. npcs.toml `coins`,
  drops.toml `coins`, `Simulation::prizes`; docs/engine/dropped-items.md "Coins". Tests: `trail_test`, `wisp_test`.
- 2026-12-22 (Claude) — Will-o'-wisps (Eddie: "Will o wisps is good. Let's do that"). At night a green light hangs by the slices' trails; come near and
  it leads you off into the woods, waiting when you fall behind. Follow it to its haunt and it turns pink and three echoes light up
  round you: they dart through you, throw slow flames, go out and light up somewhere else. Put out the one that led you and the rest go
  with it, leaving 6 to 10 coins (Eddie: "a similar value to selling a fish"). New: trail spawns that are only out at night (`when = "night"`). npc/Wisp.h, sim/SimulationWisp.cpp, render/WispView.h,
  docs/engine/wisps.md (new). Tests: `wisp_test`, `trail_test`.
- 2026-12-22 (Claude) — No enemies on the starter island and the Caribbean when you play a character (Eddie: "should have mobs turned off in our
  character selected mode"), in characters already begun too. A World Generator world still goes by its Enemies row.
  `GameSession::keepPeace`. Test: `trail_test`.
- 2026-12-22 (Claude) — Bandits along Vertical Slice 3's trails (Eddie: "Put them on slice 3 along the trail"). It has its own list now instead of
  Slice 2's: one bandit alone first, then twos and threes, then gangs with the hammer and the ice staff by the big and mystery lakes, wolves and
  vipers on the stretches between. Every size and seed is covered: a trail can be named by pattern (`start-*`, `*-ring`).
  trail_spawns.toml, world/TrailSpawns.cpp, docs/world/trail-spawns.md. Test: `trail_test`.
- 2026-12-22 (Claude) — Seven kinds of bandit (Eddie: "sword, sword and shield, hammer, martial staff, ice staff, flame fists, and bow"), each
  fighting as its weapon asks: the shieldbearer behind its shield, the hammer's few held-back blows, the staff's long strings, ice from
  far off that slows you, fists that dash in and roll out. In the tower, the camps and the roaming groups. The captain killed, the
  rest lose their nerve a while. How a type handles its weapon is npcs.toml `fight`; new style `caster`. Fixed: nobody was ever told
  a friend had died beside them, so guards and bandits didn't react. docs/engine/combat.md "People who fight". Test: `bandit_test`.
- 2026-12-22 (Claude) — The bandits have a new look (Eddie: "a version of the Archer preset on all of them"): every kind of bandit wears the Archer's
  clothes, with one of the 3 heights, a thin, medium or stocky body, a green, orange or brown tunic, and its own hair, hair colour and
  face ("varied haircuts, faces, and hair color"), all by chance. Only the
  archers carry the arrows on their back. The armour they were drawn in is gone; it was only for show. presets.toml `bandit`,
  `bandit_archer`; `look_height`, `look_frame` and `look_back` change one part of a creator look. docs/engine/avatars.md. Test: `npc_test`.
- 2026-12-22 (Claude) — The viper swarm (Eddie: "each snake should be individual ... one snake taking the head position and the rest running
  after breadcrumbs it places and attacking a player in range. If the head is attacked another will become the head"). Twenty small vipers
  that slither as one stream: it circles you and pours over you, a few at a time springing at you to bite. Hit the head and the next one
  leads. One hit kills any of them. One on each slice's map, by the big lake; `spawn viper_swarm`. npc/ViperSwarm, sim/SimulationSwarm.cpp;
  docs/engine/chain-bodies.md. Test: `viper_swarm_test`.
- 2026-12-22 (Claude) — The viper ball, the same twenty in one rolling, writhing knot (Eddie: "this snake rat King ball"; "Let's keep this one as
  an alternate"). Each killed knocks others loose, and they slither back in; a Windburst blows it apart. Not placed anywhere:
  `spawn viper_ball`. npc/ViperBall, `Simulation::ballTick`. Test: `viper_ball_test`.
- 2026-12-22 (Claude) — The ground viper (Eddie: "a ground viper as well. Not a swimming creature. Not as big. A smaller snake that attacks
  from the ground"), after a photo of a bush viper: raised green scales, about 14 ft long. It lies coiled in the grass and only
  sees you close by; then it rears, hisses, slithers up, coils and strikes, and its bite is poison. One or two at a time along the slices'
  trails and among the roaming groups. New: monsters' swings can leave a status (`status = { … }`). npc/Viper, tools/gen_ground_viper.py,
  docs/engine/chain-bodies.md. Test: `viper_test`.
- 2026-12-22 (Claude) — The moon serpent, a second serpent, from a painting Eddie sent ("We need more enemy variety. I think another
  serpent like this would be good"). Blue fading to violet, with a sail, silky fins, long feelers and three small horns, in the slices'
  mystery lake. It's calm: it swims by you, puts its head out to look at you, and glows at night. Hurt it and it fights with
  the water: a jet, waves to jump or dive under, its tail across the shore, a whirlpool. Leave it be and it calms down and heals.
  New: `manner = "calm"` for chain bodies, silks that trail behind the joints, ground effects on the water (`water`, `pull`, `core`). Fixed:
  a serpent saved with its head over the shore stood still for good, and one with its head under water was drawn all dark.
  npc/Serpent, tools/gen_moon_serpent.py, `GameSession::tickMoon`; docs/engine/chain-bodies.md. Test: `moon_serpent_test`.
- 2026-12-22 (Claude) — Swimming sounds (Eddie: "We need swimming sounds"): splashing in, strokes, treading water, wading,
  your head going under and coming up, and under the water a low bed with everything above it gone dull. The sea serpent
  splashes on its big moves and churns as it swims. audio/SoundDirector `inWater`, docs/engine/sound.md (new).
- 2026-12-22 (Claude) — Sounds for spells, from four of lentikula's CC0 packs Eddie found ("Here's one for spells", "may also be suitable
  for ice", "Maybe a laser channeling spell"): every school lands with its own (fire, ice, lightning, wind, plants,
  earth, heals), bolts from the sky and pillars of flame theirs, and the Arcane Beam lights, burns while you hold it and dies away.
  Sparks, blinks and lances sound as they're cast. Fixed: every area spell, healing ones too, had been setting off a stone
  explosion. sounds.toml `[cast.*]`, `[spell_hit.*]`, `[channel.*]`, `pitch`; audio/SoundDirector `spell`, `channel`;
  docs/engine/sound.md. Test: `sound_test`.
- 2026-12-22 (Claude) — Sounds for the menus, finds, the ATV and the golden pole (Eddie: "Anything else with missing sounds",
  with two of Kenney's interface packs, CC0). Every menu clicks, by mouse or pad; coins, cooking, chests, eating, drinking
  and farming; picking things up, with a jingle for epic and legendary; an engine on every ATV that revs through its
  gears (an outboard motor standing in); and the pole: touched, the rumble as the red spreads, the mist, and light as the boss falls,
  the red fades and the lake turns. Settings > Sound > Menus. audio/Moments, docs/engine/sound.md. Test: `sound_test`.
- 2026-12-22 (Claude) — Recorded water and fishing sounds, from a CC0 pack and a CC0 underwater recording Eddie found ("Put
  it all together"): splashes, strokes, wading, the bed under water; and fishing from the cast to the catch: the line, the
  bobber, nibbles, the bite, the reel turning, the drag running, and a jingle for a catch, a rare one, a legendary one or one
  that got away. sounds.toml takes pieces of a file (`from`, `to`), loops and .wav. Licences: data/audio/sfx/LICENSE_Water.txt.
  Test: `sound_test`.
- 2026-12-22 (Claude) — White foam round the sea serpent (Eddie: "the serpent intersecting the water surface should also
  draw white foam on the surface"). It was only drawn within 32 voxels of the camera, nearer than it fights; now anywhere
  you can see it well, and spread wider. Foam is white on the glowing lake at night too. render/WaterMask.h.
- 2026-12-22 (Claude) — Slice 3's lakes have a shelf at the waterline: the shore could be a 6 to 12 voxel step you couldn't
  walk up out of the water. Test: `slice3_test`.
- 2026-12-21 (Claude) — The Soup Pot, a shop with a cooking pot on the Caribbean island (Eddie: "We should have a shop in
  the Caribbean island with a cooking pot"; "It should say soup not stew"). An open cook-shack by the General Store: a pot
  anyone can cook at, a counter selling vegetables, fish, beer and broth, and its cook, Briar. Islands already made get
  it on the next visit. Its prices are set so cooking bought food to sell never pays. structures.toml `coast_soup`,
  traders.toml `soup`, CaribbeanGenerator `villageSites`; docs/world/economy-hub.md. Test: `hub_test`.
- 2026-12-21 (Codex) Added Open Boardwalk and the Mica - lagoon beach preset. See docs/engine/garment-fitting.md and hair_test.
- 2026-12-21 (Codex) Boardwalk, Sailor and Harbor shirts adapt to torso proportions. Added outfit Fit view, Boardwalk masking, adjustable suit clearance, torso fitting and secondary motion on Maple and Indigo. See docs/engine/garment-fitting.md and hair_test.
- 2026-12-21 (Claude) — The sea serpent's reward (Eddie: "When the serpent dies, it should drop 20 legendary serpent meat and
  legendary serpent head. We will use that in the cooking pot. To make a serpent stew. I think it should have a stamina
  increase and a passive stamina regen"). The head and all the meat make one pot of ten bowls: +70 stamina, +24
  health and 5 stamina a second for 30 minutes, even mid-swing. New food key `stamina_regen` (items.toml); npcs.toml
  `prize`; recipes.toml. Treasure left over water now floats on it, up from the bottom if need be. The pot's rows no
  longer cut off what you have. docs/engine/cooking.md (new). Tests: `serpent_test`, `farm_test`.
- 2026-12-21 (Claude) — Water plants float (Eddie: "Water plant voxels need their own tag so they can float with the same
  noise as the water. This shader should be turned on and off in the settings under the water shader"). Lily pads and
  their flowers rise, dip and tilt with the wave under them, sitting in the water rather than on it. blocks.toml
  `floats = true`; Settings > World > Water plants (Still, Floating), right under Water; needs Waves. Also two new docs
  pages, with pictures: docs/rendering/water.md and docs/engine/fishing.md. render/Mesher.h `floatCell`,
  shaders/chunk.vert `waterHeight`. Test: `smooth_test`.
- 2026-12-21 (Claude) — The ending (Eddie: "after defeating the final boss and the pocket clears, the big lake should
  turn to glowing water. Same ring out effect as the grass should overtake the water. There should be a high chance of
  pulling up the serpent"; "make it midnight when the red sky ends ... could we fade the red into midnight?"). Home from
  the golden pole's pocket the red sky, light and ground fade into midnight over 5 s, then a bright ring runs out from the
  pole and the big lake lights up behind it, for good. It has fish of its own (four new), and about two bites in three
  are the sea serpent, straight up from the bobber with no reel window, one at a time. portals.toml `ends_at`, `lake`,
  `lake_colors`; fish.toml `reel`, `one`; Settings > World > Glowing water. Console `portal corrupt lake`.
  world/Corruption.h, shaders/glowlake.glsl, docs/world/corruption.md. Tests: `corruption_test`, `fishing_test`,
  `serpent_test`, `net_test`.
- 2026-12-21 (Claude) — Deep lakes in Slice 3 (Eddie: "Maybe we can make the lakes deeper. We didn't have swimming
  before"): wading at the shore, then down to 50 to 70 voxels in the middle, where they were neck deep all over. Slice 3
  worlds already made get them where the ground hasn't been edited; Slices 1 and 2 are unchanged. Also: your own foam no
  longer covers the view in first person. worldgen/SliceChart2.h `lakeDeep`. Test: `slice3_test`.
- 2026-12-21 (Claude) — The sea serpent, first pass (Eddie, with a picture: "It should be moved as a line with bones ...
  We need a low poly model for this. Each bone should probably get its own hitbox and damage to do critical to the boss").
  A low-poly serpent of our own (tools/gen_sea_serpent.py) on a line of 26 bones: it slithers, humps out of the water,
  rears up and strikes, dives and leaps over you, reels when its poise breaks. Each bone has its own box and share of a
  hit's damage, the head twice, three times with its mouth open. Under half its health a lunge carries it
  out of the water (Eddie: "launch out of the water and slither on land"): it slithers after you with no leash, till you
  get out of its sight and it's searched a while. `spawn sea_serpent` over a lake. entity/ChainBody.h, npc/Serpent.h, docs/engine/chain-bodies.md. Test: `serpent_test`.
- 2026-12-21 (Claude) — Bridges in Slices 2 and 3 (Eddie: "We need bridges over the rivers that cut through roads").
  Every road and trail that meets a river now crosses it on a plank bridge as wide as the road, level with it, with
  rails, posts and stone banks; the road ramps up where it was too low. Beach roads that dipped under the sea are
  raised too. Part of the land (worldgen/SliceGenerator, GradedRoads `leastAt`), so worlds already made get them where
  the ground hasn't been edited. docs/world/world-generation.md "Bridges". Test: `slice3_test`.
- 2026-12-21 (Claude) — Vertical Slice 3 (Eddie: "the vertical slice map is too big right now. Can we make slice 3 with
  a few size toggles? Also we need toggles for the windiness of the trails. Less beach"). Slice 2's places on a smaller
  island: Small, Medium or Large (a sixth, under a third and half of Slice 2's land), trails Straight, Gentle, Winding
  or Twisty, and sand on about 5% of it instead of 38%. New World > Slice > Version (the slices share one Type button
  now), with the map redrawn as you choose; also on the starter island's gate (portals.toml). Slice 2 is unchanged.
  worldgen/SliceChart2.h `params3`, docs/world/world-generation.md. Test: `slice3_test`.
- 2026-12-21 (Codex) Added Aki, Ren, Kaia and Briar, eight clothing options, Amethyst hair and Amber irises. See docs/engine/avatars.md and data/avatars/wardrobe/ATTRIBUTION.txt.
- 2026-12-21 (Codex) — Mica has a credited CC BY 4.0 outfit and pixel face in client packages. See tools/avatars/boardwalk.cjs, docs/engine/avatars.md and hair_test.
- 2026-12-21 (Codex) — Added Mica and Solana beach presets, round crown ears, two swim layers and two fishnet patterns. See Avatar.cpp, AvatarPieces.cpp, docs/engine/avatars.md and hair_test. Documented resort shifts in docs/world/economy-hub.md.
- 2026-12-21 (Claude) — Swimming, finished off (Eddie: "there's no easy transition out of the water. We also need to
  be able to swing weapons in the water. Maybe at a slower rate. Naturally, we need an underwater view as well").
  Swimming at a bank or a step climbs it, jump held or not, and a sloping shore walks out. While
  swimming you fight with the air's moves at 0.6 of their speed (Eddie: "the same as the air combat set. Limited moves.
  More expected outcomes"): air lights and the plunge, which slows and stops in deep water, or slams if it reaches the
  bottom first. Under the surface: the same web of foam seen from below with the sky through
  it, then screen passes for light shafts, the web's light on the bottom, blue with distance and a slow wobble
  (render/Underwater.h; Settings > World > Under water), in any water. The third-person camera goes under with the
  head, and aiming from inside water goes through it (it used to pick the water round your eye, with a black outline
  across the screen). docs/engine/swimming.md. Test: `swim_test`.
- 2026-12-21 (Claude) — Swimming (Eddie: "I think players should have to hold a in order not to sink", and "white foam
  on the surface of the water around where the player intersects the surface"). In water over the chest the body
  swims: holding jump keeps it afloat, letting go sinks it, the strokes are slower than walking, and pushing into a
  low bank with jump held climbs out. Wading is slowed, and NPCs float on their own. The two swim clips are blended by
  speed. Foam where a body meets the water: Eddie didn't like the first try with particles ("The intersection
  between the player and water surface should be traced and a white foam should fill that part of the waters surface
  and a bit out from the player"). So each frame the bodies in water are drawn from above into a mask, cut to a thin
  band at their waterline, and the water's shader whitens that outline and a little out from it, with a ragged,
  drifting edge (render/WaterMask.h; Settings > World > Water foam). A splash going in. The held button goes to the
  server (protocol 26). docs/engine/swimming.md.
  Test: `swim_test`.
- 2026-12-21 (Claude) — The starter kit laid out (Eddie: "I want the player to also have the staff and Warhammer.
  Make sure the atv spell is bound to dpad down in the quick slot. Mp3 should be in item slot 1. Fishing rod in 3, the
  rest in the inventory not hotbar"). Kit entries can now say `slot`, `pack` and `quick`, a kit `rest = "pack"`; a
  taken slot sends the kit's item to the pack. New command `kit give <kit> [equip] [bank]`: `equip` puts the kit's
  weapons, armour, quick options and slots in place of yours, `bank` moves everything you carry into your bank first.
  game/Kits.h, kits.toml, docs/engine/characters.md "Where a kit's items go". Test: `character_test`.
- 2026-12-21 (Claude) — The new Xbox controller works on Linux (Eddie: the controller worked in Dark Souls but not
  in VoxelRPG). GLFW 3.4 only takes a pad whose model and firmware are both in its list; Eddie's Xbox Series pad has
  firmware 0509, the list stops at 0505, and the game skipped it without a word. Now data/controls/gamecontrollerdb.txt
  is handed to GLFW at start (input/PadMappings.cpp) with a line for his pad; an unknown pad borrows the line of the
  same model with another firmware; and every pad found is written to logs/game.txt, an unknown one with the line to
  add. Windows was never affected (XInput). docs/engine/settings.md "Which controllers work", BUILDING.txt. Test:
  `controls_test`.
- 2026-12-21 (Claude) — Checked Astra's Caribbean attendants (Eddie: "Think you can check and finish that code?"):
  it builds and every test passes. Two fixes: the attendants' shift hours (villagers.toml `[[shift]]`, npc/Shift.h)
  now reload with F6, and the staffing queue (GameSession `pendingShops`) is tried once a second rather than every
  frame (a shop whose worker had no room yet rescanned every structure each frame).
- 2026-12-21 (Codex) — All seven Caribbean vendors use creator outfits. Added Work apron and seeded villager avatars. See AvatarPieces, looks.txt, hair_test, npc_test and hub_test.
- 2026-12-21 (Codex) — Seven Caribbean attendants, direct station service, roomier bank entrance, raised shop awnings and smooth floor culling. See GameSession, SmoothMesher, hub_test and smooth_test.
- 2026-12-21 (Codex) — Added Ranger sweep hair, pointed ears, gloves, folded boots and a three-arrow quiver to Archer and the creator. See docs/engine/avatars.md and hair_test.
- 2026-12-21 (Codex) — Archer uses the blue Ranger tunic with a cloth hem and shoulder strap. Updated the fit, boot colors and wardrobe notes. Covered by hair_test and npc_test.
- 2026-12-21 (Codex) — Added Archer, Maris, Teo and Inez to creator presets and registered their NPC looks. See docs/engine/avatars.md, hair_test and npc_test.
- 2026-12-21 (Codex) — Softer distant wave reflections and bluer Caribbean water. Added reef lighting, fish schools, coral colors and palm and banana hammer pieces. Grass rows and mesh-only changes reuse work. See flat_test and the Caribbean rendering notes.
- 2026-12-21 (Codex) — Caribbean atmosphere. Ocean depth colors, foam, warm reflections, reef patches, wind on cloth, gulls, butterflies and four synthesized ambience loops. World settings can turn the presentation off. See docs/world/caribbean.md.
- 2026-12-21 (Codex) — Documented baked lighting, clock changes, cube fallbacks, pavement culling, Caribbean generator order, fishing zones and saved lots. Linked the guides from the shared handoff and docs index.
- 2026-12-21 (Claude) — The three tests that kept failing fixed (Eddie: "Fix the three failing tests").
  `blueprint_test`: a four-road village had no church: it tried only six places along the first road, all too close
  to its lanes (the church is 120 voxels deep), and gave up. Now each road gives it a few tries before its other
  buildings until it's placed (game/Village.cpp). `villager_test`: "Who lives here?" names four at most (as it's
  meant to, Dialogue.h); the check expected all ten. `smooth_test`: a thin branch on a diagonal runs between its
  stair-stepped logs, so a bark vertex can be about 1.67 voxels from a log's centre; the limit was 1.6 and the
  maple's tips were 1.64. The limit is now 1.75, with why in the test; nothing was drawn wrong.
- 2026-12-21 (Claude) — The staffs' movesets completed (Eddie: "Martial staff moveset is incomplete. Needs to be as
  complete as the sword and hammer. Same goes for the ice staff."). Every heavy used to be the Smash; now each light's
  heavy is its own, as the sword's and hammer's are: Rising Staff (launches), Leg Sweep (knocks down), Pole Drive
  (breaks guards), the Smash, Staff Quake (a shockwave, ground_effects.toml `staff_quake`), and heavies from a stand
  chain Smash, Pole Drive, Staff Quake. The Rimeheart Staff has them in frost (Frost Lift, Frozen Sweep, Glacial
  Drive throwing an ice spike, Permafrost) and its own running moves (Ice Vault, Avalanche). docs/engine/combat.md.
  Tests: `combat_test` (every branch of both), `hit_test`, `ground_effect_test`.
- 2026-12-21 (Claude) — The fountain finished (Eddie: "Do 1"): choosing a door. Coming near a door tells you its
  gift; the first door opened is your choice and the others shut themselves again; taking the chosen challenge's
  prize wins the pocket: it closes a moment later and the fountain is spent. The duel's prizes are no longer the
  bosses' own weapons (now the Martial Staff and three spellbooks). portals.toml `say_offer`, `say_chosen`,
  `say_sealed`, `say_won`; corruption.dat `chosen`. docs/world/corruption.md "Choosing a door". Test: `net_test`.
- 2026-12-21 (Claude) — The fountain's third door: a duel (Eddie: "Fountains 3rd door do it", then chose "A duel").
  A third arch on the pocket's edge, a way out of its own, opens on one sky room under the purple moon with a
  champion in it (npcs.toml `fountain_champion`: sword and shield, a boss's health bar, faster at half health). Beat
  it and its prize waits on the plinth (portals.toml `duel_prizes`, placeholders) and the arch leads home. The sky
  rooms' code now runs any set of rooms (`GameSession::tickRooms`; the duel is tag `D` in the `course=` line).
  docs/world/corruption.md "The duel". Tests: `corruption_test`, `net_test`.
- 2026-12-21 (Claude) — The fountain's second door: sky rooms of fights (Eddie: "Put a second one in another
  cardinal direction. This should be a door into another sub world with the floating dungeon rooms with skyboxes as
  we discussed. These can be a set of combat challenges with a prize at the end"). A second arch on the fountain
  pocket's edge, another way out than the far island's, opens onto three rooms floating far out in the same pocket:
  paved floors on hanging rock, lamp pillars, an arch at each end, walled in sky walls. Each has its own sky (night,
  red moon, purple moon) and three waves (slimes and mushnubs, wolves, bandits; portals.toml `arena`). Win a room and
  its far arch opens on the next; the last's prize waits on a plinth and its arch leads home. Leave a room half
  fought and it starts again. The sky wall (blocks.toml `sky_wall`) is the first skybox block: its faces draw the
  sky behind the world, copied each frame (`OpenGLRenderer::copySky`); Settings > Sky walls: Plain draws pale blue
  blocks. worldgen/PocketArena.h, `GameSession::tickArena`; docs/world/corruption.md "The sky rooms",
  docs/world/dungeons.md "Skybox blocks". Tests: `corruption_test`, `net_test`.
- 2026-12-21 (Claude) — Ground effects, step 2: the spell zones moved onto them (Eddie: "Do 4"). Every area, wall
  and rune spell is now a ground effect `spell:<id>`, made from its spells.toml entry when ground_effects.toml loads:
  an area a circle acting every so often for its duration (once with none), a wall's effects a strip across the way,
  a rune a circle armed after 0.6 s that the first enemy in it sets off. What they do and whom they reach are still
  the spell's (`SpellSystem::apply`, `reaches`); SpellSystem's own zone list is gone. The ground effects gained
  strips and the `every` / `enter` triggers for any definition (`Simulation::runZoneGround`). On a server the zones
  reach clients as Msg::Ground, and a rune's copy goes when the server's goes off (`groundActedThere`).
  docs/engine/ground-effects.md. Tests: `ground_effect_test`, `magic_test`, `net_test`.
- 2026-12-21 (Claude) — The Caribbean island's own fish (Eddie: "We do want a loot table for the new Caribbean
  village ... For the fish I mean"). Its sea bites nine reef fish, from sardines to the Blue Marlin, and a wreck's
  Sunken Chest; the stream's plunge pools four of their own (11 new fish, each roasted, with icons). The water is
  told apart by `CaribbeanGenerator::fishKeyAt`, given to fishing as `Spot::lake` like the slice's lakes; the map's
  Fish tab lists both. docs/world/caribbean.md "Fishing". Test: `fishing_test`.
- 2026-12-21 (Claude) — Treasure from chests and bosses, rarity, nothing lost when an instance closes, and a server's
  main world at the gate. A world's loot chest opened for the first time floats everything in it out as treasure over
  it (Eddie: "Everything floats out"; `GameSession::burstChest`, at home and on a server). Every boss now leaves a
  prize: the Crypt Lord his greatsword, the Storm Summoner the Storm Warhammer, the Flame Tyrant the Inferno Blade
  (npcs.toml `prize`). Five rarities in drops.toml `[[rarity]]` (common, uncommon, rare, epic, legendary), each with
  a colour that a drop's glow and light take and the item card names (`rarity` in items.toml, fish from their catch
  rarity; game/Rarity.h). Eddie: "Our magic weapons should be rare the rest common", "Fire fists can be uncommon".
  Items left lying in a closing pocket move to the same place in the world it was cut from; in other instances
  they come out of the gate home (Eddie: "they should just spit out the portal"; `PortalDirector::rescueGround`).
  Items over ground not loaded yet wait instead of falling through (`GroundItems::loaded`). Another game's gate now
  lists the server's own main world too, out by its gate (`RealmServer::worldList`). docs/engine/dropped-items.md.
  Tests: `boss_test`, `net_test`, `portal_test`.
- 2026-12-20 (Claude) — Dropping items, a register of what's on the ground, and eating from the inventory (Eddie:
  "We need a way to drop items. Make sure a registry keeps track of items on the ground. ... Also we should be
  able to eat food from the menu"). Every item lying in a world is now a record in its own `GroundItems`
  (world/GroundItems.h, moved out of Woodcutting: chopped wood, chests, prizes, thrown cans and players' drops all
  go through it; saved in drops.dat as before). In the inventory: the drop key (Q, new `drop_item`; Ctrl: the
  stack), dragging a stack out of the windows, or a click on a slot, whose card then stays up with Drop one /
  Drop all and, for food, Eat; food also eats with E or a double click. Drops and eating are requests
  (WorldRequest Op::Drop, proto VERSION 25), so they work on servers. You don't pick your own drop straight back
  up until it's lain still and you've stepped away. docs/engine/dropped-items.md. Tests: woodcut_test, net_test;
  checked in game (the card, eating, dropping).

- 2026-12-20 (Codex) — Settings > Light > Light bake selects Classic or Architectural. Architectural bakes downlights, window daylight and stronger neon with half-cell wall blocking. New Amber Streetlight in the Caribbean hammer group. Streetlights and new pier lanterns follow each world clock from 18:00 until 06:00 in both light modes. See docs/world/caribbean.md and glass_test.
- 2026-12-20 (Codex) — Hammer Signs tab with saved lettering, tube and board finishes, two sizes and placement preview. New plan walls and rooms keep at least two voxels. Coastal shells pair exterior paint with interior plaster. Guest desks, kitchen counters and market shelves in the Caribbean kit and new villages. See docs/world/caribbean.md.
- 2026-12-20 (Codex) — Caribbean village paving, lanterns, benches, planters, shutters, rails, awnings and varied roofs. Original grayscale patterns use the detailed building shaders and registry colors. Connected cyan and pink neon signs use registry RGB and matching hammer blocks. Flat paving now culls duplicate terrain tops during meshing. See docs/world/caribbean.md, flat_test and smooth_test.
- 2026-12-20 (Claude) — The way home from a server, seamless, and the character's Join page (Eddie:
  "Seemless way home. Whether on a server or home, there needs to be a list of available worlds and
  instances per save. The join server tab should allow a connection to a new server or open your home
  worlds as well"). On a server you came to with your character, its gates' menus list your home save's
  worlds (your island and its open instances with a gate); the one picked opens in your game behind the
  server's gate for 45 s, and walking through closes the server's connection with you home, nothing
  loading (main.cpp `homeWalk`, `startHomeWalk`, `crossHome`; console `portal home list|<n>`). Servers
  you've been to are remembered (saves/servers.txt, game/ServerWorlds.h) and offered on gates. Select
  Character has **Join a Server**: an address or a server you've been to, its worlds the busiest first
  (join one as the character, out of its gate: `joinServer`'s `world`), and the character's home worlds to
  play straight into. World Generator's Join Server is as it was. Tests: character_test (lists, known
  servers, Arrive); checked in game against a local server (menu → the server's Caribbean island → home
  through its gate, seamless).
- 2026-12-20 (Claude) — A seamless walk into another game's server (Eddie: "a 45 second connection
  into an option instance or persistent world on another server. They should have an option to
  select and worlds should be sorted by player count. For now, this portal should only work for the
  connecting player"). A gate's "Connect: a server" now asks the server for its worlds (Msg::WorldList:
  open instances with a gate and the kept worlds, with player counts; RealmServer::worldList) and lists
  them on the gate's menu, the busiest first. The one picked is watched round its gate and drawn through
  yours for 45 seconds (main.cpp `walk`, `tickWalk`; a kept world not open yet opens for it); walking
  through, your worlds are saved and closed and the watch connection becomes your player connection
  (Msg::Arrive with your character; ServerHost "Arrive"), with no loading screen. Only your game has the
  link. "Close the way" on the menu; console `portal server <address>`, `portal walk <n>|close`. A
  server's copy of a world is never stepped or saved by a local game (Worlds `Entry::mirror`). Refused
  on arrival: sent home. Protocol 24. Tests: net_test "walking in from another game's gate"; checked in
  game against a local server (starter island → the server's Caribbean island → home).
  docs/engine/characters.md.
- 2026-12-20 (Claude) — Characters kept apart from worlds, kits by world type, servers through
  gates (Eddie: "I want this to be a bit like terraria. Where the character is saved independent
  of world"; "We need a starter kit. All world types should use a starter kit from now on, but we
  should be able to change kit by world type"; "move server joining into the portals. Put in the ip
  at the portal"; "The new server should receive our newly created character data"). The main menu
  has two tabs: Select Character (Play, Create New, Delete; a character's home is its own Starter fish
  island, `home-<name>`, where Play always takes it) and World Generator (New World, Load World, Join
  Server; each world plays its own player in its player.dat, as before: Eddie, "The other worlds should
  use the world specific character unless we use a dev tool to select a different character"; the dev
  console's `character <name> | world | list`). A character is `saves/characters/<name>/character.dat`
  (game/Characters.h); a world keeps only where it is (`players/<name>.dat`). kits.toml: named kits,
  `include` of the `kit` command's lists (Kits::packOf), `[world]` by world type (starter for all but
  flat), given once when a character is made. Hello carries the character and a server takes it as it
  comes (protocol 23); what it sends back is saved into the character file. Any gate's menu: Connect: a
  server (type its address; Realm::servers); walking through joins it as your character, its gate's
  Home (or `portal home`) brings you back. Not seamless yet (a loading screen). docs/engine/characters.md;
  tests `character_test`, `net_test` "a character of its own".
- 2026-12-20 (Claude) — Gates connect to any world (Eddie: "Instead of closing an
  instance portals should also be able to disconnect from an instance. Portals in
  the slice should be able to connect to the Caribbean island as well"; "Portals
  essentially let a player travel to whatever other portal is available"). Every
  world's gate is paired with at most one other world's (world/Realm.h `connect`,
  `disconnect`, realm.dat `link` lines); a gate's menu disconnects it, connects it
  to home or any open world, or opens a new one onto it, so several worlds stay open
  at once. An instance's clock now runs only while nobody's in it and no gate opens
  onto it (after a boss or a close it counts down as before). Seamless both ways for
  every pair (PortalDirector::syncGates); trip worlds' gates have menus on servers
  too (Msg::RealmState `pair` lines, protocol 22). Console `portal connect`,
  `portal disconnect`. docs/world/dungeons.md "Portals"; tests `hub_test`,
  `portal_test`, `net_test`.
- 2026-12-20 (Claude) — The Caribbean island as the economy hub (Eddie: "I'm thinking
  about making this our main economy hub"; "No npcs yet just interactable blocks for
  menus"). The starter gate's menu has **Caribbean Island (kept)**: a kept world
  (portals.toml `persistent = true`, world/Realm.h) with no clock and one folder that
  stays when the gate closes, so every trip goes back to the same island; `portal reset
  caribbean` wipes it to grow it again while Astra refines the generator (Eddie: "Console
  command is fine"). Six shops and the bank, each a counter in one of its buildings
  (structures.toml `shop_counter_{m}`, placed by the buildings' new `fittings`): General
  Store (anything, at half), Tackle (fish), Mango Cafe (meals; buys crops and food), Hula
  Bar (drinks), the Smith in Boat Repairs (weapons and armour; buys weapons, gear, pelts),
  the Spell shop in the Ice Cream Stand (spellbooks), the bank in the Ocean View Inn.
  Traders now buy by kind (traders.toml `buys` words: game/Trade.h `kindOf`); boss and
  course prizes aren't sold. docs/world/economy-hub.md; test `hub_test`.
- 2026-12-20 (Codex) — Caribbean summit switchbacks, waterfall walk, four cascades and exposed limestone. Shared slice grading in GradedRoads.h. See docs/world/caribbean.md and flat_test.
- 2026-12-20 (Codex) — Caribbean Village island and fourteen Caribbean hammer pieces. The expanded island has 30 apartment rooms, 20 hotel rooms and a covered portal. The northern mountain covers roughly three quarters of the enlarged island. The Caribbean mountain biome grows broadleaf groves, ferns and ground cover in place of fixed mountain palms. Generated palm trunks use the tube renderer and the lodging rooms use interactive doors. See docs/world/caribbean.md and flat_test.
- 2026-12-20 (Claude) — Enemies along the slices' trails (Eddie: "Instead of
  roaming enemies, I want to place spawns along the trail. We should be able
  to tweak spawns per trail as we go forward"). Every trail has a name
  (starter-lake1, big-ring) and its own groups in
  data/registry/trail_spawns.toml: lone wolves near the start, packs with a
  Bladefang out by the big and mystery lakes. Beaten, they're back in ten
  minutes once you've gone. Console trail add, remove, list, tp, reload,
  reset: stand somewhere and place a group. A change shows in a world already
  begun. See world/TrailSpawns.h, docs/world/trail-spawns.md, trail_test.
- 2026-12-20 (Claude) — Wolves move (Eddie: "Wolves are stiff too right
  now"). The body points the way it runs while the head stays on you; it
  banks into turns, bends along its back, lies along slopes, and its tail and
  ears trail. It takes a moment to get going and to stop. Its paws go as fast
  as the ground does. Bites, the pounce and the Bladefang's cuts coil before
  they spring. In the ring round you a wolf now stops to snarl or darts in
  and breaks off; the Bladefang howls as a fight starts; out of one they
  sniff about, no two in step. Settings > Characters > Monster motion: Plain
  for the body part of it. See character/MonsterMotion.h (four),
  docs/engine/combat.md "Monster moves", wolf_test. Protocol unchanged.
- 2026-12-20 (Claude) — The Mushroom King's clearing, the slices' miniboss
  (Eddie: "yeah build the clearing with the mushroom king"). At landmark 4
  of both slices: levelled ground beside the road, ringed by giant glowing
  mushrooms, two standing stones at the way in. He wakes as you walk in,
  and once beaten stays dead in that slice. He leaves Call the Mushnubs
  floating where he fell: any NPC can have a prize now (npcs.toml prize).
  Console portal corrupt tp 4. Servers and clients need the same build
  (protocol 21). See SliceGenerator::kingSpot, GameSession::placeClearing,
  Simulation::prizes, king_test.
- 2026-12-20 (Claude) — The Mushroom King moves (Eddie: "the mushroom king
  does not have a good enough movement for now. Way too stiff"). Ten moves
  posed by hand from his own clips, slow to wind up and fast to strike:
  punches and club swings that run on into each other, an overhead slam, a
  stamp, a rush, a hop back, a roar as the fight opens, and a leap that
  comes down with a shockwave (twice running under half his health). Over
  them he has weight: he swings round chest first, leans, sidesteps on his
  feet, his cap and arms lag, he squashes as he lands, and a hit rocks him
  instead of freezing him. His walk no longer slides. The sky world's King
  has it all too. Settings > Characters > Monster motion. See
  character/MonsterMotion.h, docs/engine/combat.md "Monster moves",
  mushroom_test.
- 2026-12-20 (Claude) — Dropped items come in kinds (Eddie: "One would just
  be falling on the ground. Another should be a floating glowing and spinning
  to indicate an item waiting to be picked up"). data/registry/drops.toml:
  ground and treasure. Every item now shows when dropped (only blocks did),
  and players on a server see them (Msg::Drops). Settings > Item glow.
  Console drop <item> [count] [kind]. See game/DropKinds.h,
  render/DropRenderer.h, docs/engine/dropped-items.md, woodcut_test, net_test.
- 2026-12-20 (Claude) — Grass is drawn through portals, thinning with your
  distance through the opening as it does on this side (Eddie). Each portal
  in view keeps its own grass maps. See main.cpp grassRound.
- 2026-12-20 (Claude) — The fountain's door and far island (Eddie: "This
  door will go to an island visible in the distance. There will be a
  platforming challenge attached to this door"). A lane is cleared from the
  fountain to a door at the island's edge. Open it and its doorway is a
  portal to an island 1500 voxels out. About 40 stones climb from there,
  curving back to end straight above the fountain, so you can drop down
  (Eddie). A fall on the way puts you back on the last wide stone. A prize
  waits at the end (a placeholder list: portals.toml course_prizes). Portals
  within a sky or pocket world now show its far islands. Console portal
  corrupt door, open, far, end. The end doesn't darken the fountain
  under it (LightTable::skyGap). See worldgen/PocketCourse.h, corruption_test,
  net_test, glass_test and docs/world/corruption.md. Servers and clients need the same
  build (protocol 20).
- 2026-12-20 (Claude) — The shrine's fountain, step 1 of the spell shrine
  (Eddie: "a pocket island will be created like with our boss fights. No
  sky effect change this time. The grass should turn a bright green in the
  circle like neighborhood grass"). On landmark 3 of both slices: touch it
  and the circle turns to lawn, white mist rises and you're on the island.
  No boss: touch the fountain there to go home; it isn't used up yet. A
  pocket has a big clearing round it, trees only toward the island's edge
  (portals.toml clearing). A
  pocket's colours and words are data now (portals.toml blood, lawn, ring,
  mist, say_*); structures can spray (structures.toml spray). Both sides of
  a pocket keep one time of day. Console portal corrupt tp 3. Slices made
  before this keep the post there. See corruption_test, net_test and
  docs/world/corruption.md "The fountain".
- 2026-12-20 (Codex) — Ordinary nights gain layered blue distance haze,
  drifting moonlit clouds and shooting stars. See Sky.h, aerial.glsl and
  docs/rendering/overview.md. Check midnight and noon in third person.
- 2026-12-20 (Codex) — Closing a slice closes its pocket worlds. The starter
  gate skips subworlds, including stale save entries. See Realm.h, Portals.cpp,
  RealmServer.h and portal_test for manual close, expiry and reload.
- 2026-12-19 (Codex) — Fantasy nights, moonlit water and fireflies.
  Shared fire, frost and shock impacts light nearby surfaces and characters.
  See docs/rendering/weapon-effects.md, elements.toml, Sky.h and hit_test.
- 2026-12-19 (Codex) — Legendary weapon effects follow the held model.
  Storm arcs, Inferno embers, Rimeheart mist and tinted trails use
  weapon_fx.toml and render/WeaponEffects.h. See docs/engine/combat.md
  for authoring and hit_test for profile and emitter checks.

- 2026-12-19 (Codex) — Rimeheart Staff in Test Play and kit weapons.
  Frostbind leads into Ice Lance or Glacier Break. Retimed Heaven Sweep
  on both staffs so peak speed lands during contact. See docs/engine/combat.md,
  tools/gen_held_models.py, hit_test, ground_effect_test and icon_test.

- 2026-12-19 (Claude) — A second golden pole, the Flame Tyrant and the
  Inferno Blade (Eddie: "For the landmark, I want another golden pole ...
  create a purple sky and but keep the red mist veil. This boss should use
  the asmon skin and a fire sword with similar abilities to the hammer").
  It stands on Slice 2's rare landmark ("that sometimes spawns when an
  extra road is spawned"), in the Glimmer meadow, and opens its own pocket
  (portals.toml ember_pocket) under a purple moon; the ring, wall and
  ground stay red. The boss is the Storm Summoner's fight in fire, 750 HP.
  The blade has the storm hammer's chains on the sword's moves, with fire
  pillars, and every hit burns; it's in the Test Play kit. A world can have
  several poles, one at a time, beaten ones staying cold
  (corruption::State::spent). The Slice 2 trip portals (with plants and
  without) now open seed 4, which has the pole; they were seed 7, without
  one. Console portal corrupt tp 2. Slices made
  before this keep the post there. See boss_test, corruption_test,
  ground_effect_test, net_test and docs/world/corruption.md.
- 2026-12-19 (Claude) — A world without plants (Eddie: "make it so
  decorations and plants don't spawn on the grass. This should be a
  setting that can be toggled"). Leaves plants, bushes, logs and stones
  off all dry land; trees, grass blades and water plants stay. New World >
  Extras > Plants (Enemies moved into that row), "Slice 2, no plants" at
  the gate next to Vertical Slice 2 (portals.toml land_plants), console
  landplants on|off. Saved as landplants in world.vxrp
  (TerrainGenerator::setLandPlants). Protocol 19. Test scripts gained
  frames <label> and newworld ... bare. See portal_test and
  docs/world/world-generation.md "A world without plants".
- 2026-12-19 (Codex) — Closed missing shard mesh faces at grid boundaries
  (CharacterModel.cpp, icon_test). Inset the Storm Warhammer bolt on both faces
  in gen_held_models.py. Added kit weapons for player weapons and combat tools.
  See Commands.cpp and completion_test.
- 2026-12-19 (Codex) — Renewal Charm restores 3 HP/s in the active loadout.
  See items.toml, SpellSystem::statusTick and spell_test.
- 2026-12-19 (Codex) — Meal healing ends 15 seconds after eating. Max
  health and stamina retain their duration. See Human::tickFood, cooking
  and inventory tooltips, and fishing_test for staggered meals and saves.
- 2026-12-19 (Codex) — Smoother swing recovery and roll landings,
  walking momentum on lights and weight-sensitive hit feedback.
  See CharacterAnimator.cpp, CombatMoves.cpp, VoxelPhysics.cpp and
  Impact.h. Check combat_test and third-person dodge scripts.
- 2026-12-19 (Codex) — Combat testing packs (kit food, kit potions,
  kit combat), timed status labels and poise bars. Player melee extends
  through contact, and held movement steers the roll exit. See
  docs/engine/combat.md, game/Commands.cpp, game/Combat.cpp,
  physics/VoxelPhysics.cpp and ui/HudScreen.cpp. Check combat_test,
  hit_test and a third-person kit combat + cast bark_skin run.

- 2026-12-18 (Codex) — The golden pole summons a fixed red moon with a
  crimson horizon and cool fill. The clock keeps running. Reuse day, night
  or red moon lighting from data/registry/encounter_skies.toml (F6).
  See docs/world/corruption.md and src/render/EncounterSky.h. Compare
  normal night with pole activation at noon and return from the pocket.
  Grass now shares blade seeds and ranks across resolutions. Short cards
  grow through a full 36 voxels and fade out over 57.6. Check a
  forward run at Short and Full in the seed 7 valley.
  Placed grass and flower sprites use a fixed stem seed and fade by texture
  coverage as tufts grow. Test Short in third person after terrain and mesh
  jobs finish and the grass maps have refreshed (at least 192 more frames).

- 2026-12-18 (Codex) — Matched grass card heights to short blades across
  both distant ranges. Placed plants look larger near the camera in both
  modes. Compare the seed 7 valley at ground level and above the grass
  (grass.vert, grasscard.vert, grassfar.vert and chunk.vert).

- 2026-12-18 (Codex) — Settings > Nature > Trees > Vegetation shader adds Anime
  alongside Classic. Leaf cards turn toward the camera and share crown
  lighting with distant trees. Grass shading follows the wind. Both modes
  ease blade and clump density changes and overlap grass grids. See
  shaders/vegetation.glsl and docs/rendering/lod.md. Compare vegshader 0
  and 1 in the seed 7 valley, then move through the grass at both densities.

- Vertical Slice 2 (Codex). Added the seed 7 beach start to the shared
  gate menu, including the starter fishing island. See portal_test.
- Phase two (Codex, 2026-12-18). Storm Summoner holds still and shields,
  marks a ten-second lightning blast amid arena strikes, then roars while
  vulnerable and resumes at 1.25x speed. See boss_test.
- Storm Summoner (Codex, 2026-12-18). New corrupted pockets use a giant
  placeholder with the Storm Warhammer, an opening taunt and three health
  bands. See docs/world/corruption.md, boss_test and corruption_test.
- Avatar conversation motion (Codex, 2026-12-18). Eyes lead head turns,
  speech can nod, and stamina changes breathing. Face > Expressions adds
  Preview listening. See FaceMotion.h and hair_test.
- Avatar expressions (Codex, 2026-12-18). Added Grit and Relief, landing,
  critical health and recovery cues, plus four event buttons under Face >
  Expressions. hair_test covers speech, blinks, damage and recovery.
- Avatar Gear tab (2026-12-18, Codex). Preview six worn slots, clear gear
  and try wind or Moves without affecting inventory or presets. Refined
  chest plates, tapered gauntlets and fitted headgear. Smoothed long hair
  over packs. See docs/engine/avatars.md and hair_test.
- Avatar hair clearance (2026-12-18, Codex). HairFit samples equipment edges
  across torso heights and measures both pauldrons independently. Covered
  by hair_test on all bases.
- The rest of the server work (2026-12-18, Claude; Eddie: "Okay fix the rest of what's missing on the server").
  Protocol 18. **Spells and projectiles:** others' spells, arrows, ice spikes and thrown cans are now drawn in your
  game: the server sends `Msg::Spell` (by name) when a spell is delivered, when its bolt or rune is gone, when a
  projectile is loosed and gone, and every spell's flash. The game draws copies that reach nobody
  (`SpellSystem::show`, `Simulation::mirrorShot`) and plays the flashes. **Monsters' swings:** a monster's swing,
  a hopper's lunge and a cast go in the snapshot, so a joined player sees wolves bite and leap, not stand idle.
  **The golden pole:** works on a server. Touch it, the server makes the pocket and runs the spread, the clients
  get its state with the realm's text, and `RealmServer::tickCorruptions` moves everyone inside across (seamless
  near the circle: the game watches the pocket). It also handles the fall off the island, the way out when you
  die, and the way home when the boss falls (`PortalDirector::touchPole` and `corruption::wayOut` are now shared
  with single player). **The console:** an admin's game can run every console command on the server (`fill`,
  `village`, `blueprint`, `flatten` …): game/Commands.cpp is in voxelrpg_core now (the debug overlay's switches
  moved to game/DebugLayers.h), run by `ServerHost::gameCommand` with the admin's own dev tools. tests/net_test.cpp
  "spells and projectiles", "a monster's swing", "the golden pole on a server" and the admin's fill. Seen on
  VoxelRPG-Server with the game joined: a storm rune wolf's spark fan flying and hitting, its bites and leaps
  playing. docs/engine/multiplayer.md "Spells and projectiles", "The golden pole".
- Ground effects over a server (2026-12-18, Claude; Eddie: "Do the server work"). The shockwaves, the lightning and
  the wolves now show for everyone on a server, not only where they were left. The server sends `Msg::Ground`
  (protocol 17: by name, whose, where, delay, pips) when one is left and when it goes off; the game's copy of a
  server's world is a mirror (`Simulation::mirror`) that copies them in to draw and never leaves, hits or summons
  on its own (before, a caster's own Thunder Slam would have called up wolves only in their game). A summons
  comes with its summoner (`SpawnMsg::summoner`), so your wolves are on your side in your game. New console
  command `ground <effect> [distance] [pips]` (the game's, and the server's for admins). tests/net_test.cpp
  "ground effects" (both clients told, by name, when left and when it falls; a mirror makes, hits and summons
  nothing; a wolf's summoner arrives); seen on VoxelRPG-Server with the game joined: the mark, the bolt, the
  Earthshaker ring and two wolves, one each. docs/engine/multiplayer.md "Ground effects".
- The Storm Warhammer's lightning links and patterns (2026-12-18, Claude; Eddie: "yeah lets do that. we may want a
  few more dynamic lightning patterns for each additional spell"). The hammer's moves are now its own copies of the
  iron warhammer's, each with its own shape of lightning (more bolts a focus pip): Rising Thunder (a line racing
  out ahead, then RB into Thunder Swing), Storm Hammerfall (a crown round the impact), Storm Earthshaker (the
  shockwave, then spokes walking out behind it; RB into Thunder Swing) and Thunder Meteor (a spiral winding out
  from the landing; RB into Thunder Swing). New in movesets.toml: `like = "<attack>"` (an attack copies another's
  table, its own keys over it; name and description are its own) and `pattern = "ring" | "line" | "spokes" |
  "spiral"` on ground effects entries (`steps`, `spacing`). Plunges now leave ground effects as they land (their
  clock jumps past the strike time). tests/ground_effect_test.cpp checks the copies, the links and each pattern's
  shape and count.
- Avatar wardrobe (2026-12-17, Codex). Added hairline height and recession,
  independent root, tip and highlight colours, shirt hem motion and pose
  corrections. Fitted equipped gear to avatars and added a Dusk Guard
  example using a shared creator preset.
- Hair and clothing physics (2026-12-17, Codex). Added sheltered wind,
  movement drag, generated fringe motion, hair segment contacts, fitted
  sleeve and torso clearance, and a creator wind preview.

- Avatar awareness and defense (2026-12-17, Codex). Spotted, parry,
  perfect dodge, blocked and broken guard reactions. Test event buttons
  in the creator. The player's alert resets after three seconds unseen.

- Combat and environmental reactions (2026-12-17, Codex). Humanoid damage
  flashes layer with outlines. Added avatar flinch, focus and fatigue,
  status and falling reactions, plus a Test hit preview.

- Speech reactions (2026-12-17, Codex). Six avatar expressions follow
  sentence timing. Face > Expressions previews poses and example lines.
  The saved mood returns when speech ends.

- Avatar grooming (2026-12-17, Codex). Added belly depth, brow angle and
  thickness, sculpted beard length and separate facial hair RGB. Adjusted
  the builds and grooming of Asmongold, Hasan and Jack Black.

- Face proportions (2026-12-17, Codex). Face > Proportions edits the jaw,
  chin, cheeks, nose and eye spacing. Updated Asmongold, Hasan and Jack Black.
  AvatarShape fits accessories. hair_test checks all four bases.

- Creator preview (2026-12-17, Codex). CharacterScreen holds six inspection
  angles or a dragged angle while changing tabs. Speak plays the current
  voice line from any tab. Scripted charturn holds the same way.

- Thunder Slam and the lightning wolves (2026-12-17, Claude; Eddie: "we should be able to end that chain with right
  trigger to do a ground slam which places a lightning wolf summon ground effect. it should do immediate ground
  damage sending entities upwards then strike lightning. number of pips indicates how many allied lightning wolves
  spawn"). RT after a Thunder Swing: the hammer into the ground (movesets.toml `sw_thunder_slam`). At once
  everything standing within 16 voxels is hit and thrown up (ground_effects.toml `thunder_quake`), then 0.55 s later
  lightning falls on them (`wolf_call`: unavoidable, slams them down) and calls one Stormfang (wolf_rune_storm) on
  your side for each focus pip the slam spends, for 40 s. Ground effects can now emit summons (`emit = { summon,
  count, per_pip, life, spread }`, a placed one remembers its attack's pips) and act at once (`telegraph = 0`).
  Summons no longer carry their type's loot pack (any spell summon could be searched for loot). Stormfall stays the
  cast's own RT. tests/ground_effect_test.cpp (the slam chains, a dummy thrown 12 voxels up before the lightning,
  0 / 2 / 3 wolves for 0 / 2 / 3 pips, on your side).
- Thunder Swing throws lightning (2026-12-17, Claude; Eddie: "chaining the lighting with right button should swing
  the warhammer forward and cast a spell throwing lightning forward. not a ground effect. this can be spammed
  continuously until running out of stamina"). Call Lightning then RB: the Storm Warhammer swung forward, and a bolt
  of lightning thrown ahead (spells.toml `thrown_lightning`: a shock projectile at 150 voxels a second, through the
  first body). RB again swings back the other way with another bolt, and round again (`sw_thunder_swing` /
  `sw_thunder_swing2` chain into each other) until the stamina runs out, 18 a swing; RT from any of them is Stormfall.
  New: an attack's `cast_spell` in movesets.toml (the swing casts a spell at its strike, from the swinger, no mana:
  `Simulation::castEffects`). The bolt is drawn as spell projectiles are (a bright shot with shock sparks).
  tests/ground_effect_test.cpp (6 swings and 6 throws from full stamina, a hit 45 voxels ahead, no mana spent).
- Stormfall's second phase of lightning (2026-12-17, Claude; Eddie: "chaining the lightning strike with right
  trigger should slam the hammer and bring down another phase of lightning. Depending on number of pips, lighting
  will increase"). Call Lightning then RT: the hammer slammed down, its crackling ring, and bolts round you 22 voxels
  out falling one after another (ground_effects.toml `storm_bolt`: 0.7 s marks, unavoidable): 2, and 2 more for each
  focus pip the slam spends (3 pips: 8). An attack's `ground_effects` entry can now leave a set: `count`, `per_pip`,
  `spread`, `stagger` (movesets.toml; `Simulation::leaveAttackGrounds`, a placed one's delay). Bolts no longer draw
  their pieces right by the camera (one behind you filled the screen). tests/ground_effect_test.cpp (2 with no
  focus, 8 with 3 pips, staggered, the one ahead hits); docs/engine/combat.md, docs/engine/ground-effects.md.
- The Storm Warhammer and Call Lightning (2026-12-17, Claude; Eddie: "since we are making the new warhammer and it
  is a 2 handed weapon, it has access to left trigger. left trigger should summon the 3 second delay lightning strike
  where the caster is looking. This is a mix of a few systems. The hammer, uses a spell, which places a ground effect.
  after using this spell, they can use right button and trigger to chain into new combos"). A new two-handed hammer
  (items.toml `storm_warhammer`, in the player kit; a bigger model with a two-faced maul head, brass bands and a
  lightning stripe: tools/gen_held_models.py `storm_warhammer()`) with the warhammer's moves. LT casts Call Lightning
  (spells.toml `call_lightning`): a mark on the ground where you look, a ring closing in as the 3 s run out, then a
  bolt; everyone in the 12-ft circle is hit, guarding or rolling or not (ground_effects.toml `lightning_strike`:
  `shape = "circle"`, `trigger = "once"`, `telegraph`, `unavoidable`). RB during the cast chains into Thunder Swing,
  RT into Stormfall (a crackling ring all round: `storm_ring`). New pieces, each usable by anything else: spells
  `delivery = "ground"` (leaves a ground effect where you aim), spells' `next_light` / `next_heavy` / `combo_from`
  (a cast chains into attacks), items' `two_handed` (no off hand in combat; its own LT move wins over the off hand),
  `combat::shotHit`'s `unavoidable`, `SimEvent::GroundActed` (a blast sound, the bolt, the shake). The mark and the
  bolt are placeholder lines (BoxRenderer) until the decal shader. Not over a server yet. game/GroundEffects,
  sim/Simulation (`runGroundEffects`), game/Spells, sim/SpellSystem, game/CombatMoves, game/CombatKit, entity/Player,
  game/ItemRegistry, game/Hands.h, main.cpp, audio/SoundDirector; tests/ground_effect_test.cpp (and magic_test's count
  of deliveries); docs/engine/combat.md "Two-handed weapons and the left trigger", docs/engine/ground-effects.md.
- Ground effects, step 1: the system, with the shockwaves on it (2026-12-17, Claude; Eddie: "Anything left on the
  ground that has an effect and a condition for the stateless object to be destroyed. For things like the
  warhammer's ground attack, this should be a rune"; then "ground effect is better"). Something left on the ground is
  a definition in data/registry/ground_effects.toml (F6 reloads it) placed by `Simulation::leaveGround`: which one,
  where, its facing, its owner, when, how strong; its size comes from its age (`runGroundEffects`). A short-lived one
  is gone when the chunk under it unloads. Attacks leave them with `ground_effects = [{ id, at, where, offset }]` in
  movesets.toml (`AttackDef::grounds`, any number per attack, at the strike or a time into the swing). The
  warhammer's Earthshaker and the greatsword's slam now leave `earthshaker` and `greatsword_slam` instead of
  `effect = "shockwave"`, with the same numbers: they play exactly as before (boss_test and hit_test print the same).
  Built: rings acting as their front passes; the rest of the format (circles, strips, enter / every / once,
  breakable, unavoidable, persistent, emitters, looks) is planned in docs/engine/ground-effects.md, and the loader
  logs what isn't built yet. Replaces `Simulation::quake` / `runWaves` / `waves()`. game/GroundEffects.h/.cpp,
  sim/Simulation, game/Combat (the attack's list, `bladeOnly`), main.cpp (particles and camera shake from the
  definition); tests/ground_effect_test.cpp.

- Instances that close with the one they came from, and the portal you really travelled through as your respawn
  (2026-12-17, Claude; Eddie: "slice closed so now i'm trapped in the corrupt. This should instead send you to the
  spawn island ... I wanted the intentional world travel portal to be last spawn when the slice is still open. We may
  have other instance dungeon that follow this rule"). Each instance records the one it was opened from
  (`realm::Instance::parent`, saved in realm.dat); when that closes, so does it (`Realm::tick`, `Event::withParent`), and
  anyone in it goes to the main world. A portals.toml kind with `respawn_portal = false` (the corrupted pocket) doesn't
  set your portal respawn going in or out (main.cpp `switchFocus`), so dying there offers the slice's gate.
  world/Realm.h, game/Portals.cpp, main.cpp, portals.toml; tests/corruption_test.cpp; docs/world/dungeons.md,
  docs/world/corruption.md.
- The corruption's ring, a red sky at once, falling off the pocket, and respawning out of it (2026-12-17, Claude;
  Eddie: "respawning in the corrupted world send you to the corrupted world spawn ... it should be the previous
  world"; "don't like the cylinder of mist ... the sky globally turning red ... is more striking"; "create a ring on
  the ground where the mist will be and then have it slowly grow then dramatically rise and transport you"; picked
  "Floating, fall = death"). Touching the pole turns the whole slice's sky red at once. A ring glows on the ground
  at the circle with a low band of mist on it, both growing as the land is copied; when the circle is complete the
  mist rises into a tall wall over 1.6 s and you cross behind it (walking in later too, and the trip home), the wall
  sinking back into the ground on the other side. Falling off the pocket's island kills (main.cpp `pocketFloor`,
  straight to the death menu), and dying there offers the world it came from, just outside the circle on dry land
  (`pocketWayOut`; before, the way out was saved at height 0 and any portal since replaced it). The pocket draws no
  distant terrain: the height map drew its floating island as a blob with walls down to the world's floor. No roaming
  spawns in a pocket (a slime spawned past the island hung in the void: nothing out there loads, so it never fell). A sky world's distant
  view (the starter island's) is kept with its world on a portal trip, like the normal far view (main.cpp `FarKept::sky`):
  before, it went on drawing in every world after it, hung in the pocket's void, and was saved into their folders. `portal
  corrupt` with no pole built yet takes you to its site; the pole goes by the big lake's landmark (SliceGenerator
  `isPole`). shaders/corrupt.glsl, render/Sky.h, world/Corruption.h (`ringY`), main.cpp; docs/world/corruption.md.
- The golden pole and the corrupted pocket world (2026-12-17, Claude; Eddie's design: "interacting with this pole
  should start what we should call a corrupted pocket world. Chunk by chunk spiraling around the pole should be
  copied and saved"; "Let's just use a placeholder boss for now"). A golden pole on a stone pedestal at the
  Vertical Slice's landmark 5 (structures.toml `golden_pole`, station "pole"; SliceGenerator `isPole`: the big lake's `ring` landmark).
  Touch it: the sky and light turn blood red, and over 8 s the ground round it turns red chunk by chunk in a
  spiral while each chunk is copied (on workers) into a new instance, cut into a floating disc with a ragged
  underside. Then everyone inside the circle is moved into the pocket world where they stand; from outside the
  circle is a veil of mist, and walking into it takes you in. The boss (a placeholder: the crypt lord) rises by
  the pole; when it falls the pocket closes 15 s later and you're moved back where you stand, the land itself
  again and the pole spent. Numbers in portals.toml `corrupted_pocket` (radius, rim, spread_seconds, underside,
  boss); world type `pocket` (worldgen/PocketGenerator.h); world/Corruption.h/.cpp (the state, spiral, cut,
  copying), GameSession `beginCorruption` / `tickCorruption`, main.cpp `touchPole` / `tickCorruptionHere` /
  `crossCorruption`, `PortalDirector::closeHere`; the red and the veil in shaders/corrupt.glsl (every world
  shader, the far land and the sky). Console `portal corrupt [tp|state|win]`. Single player only for now.
  Also: a realm's "closes in 1 minute" isn't said just after a boss's shorter clock. docs/world/corruption.md.
  Test: corruption_test.
- Facial hair and Jack Black (2026-12-17, Codex). Design > Shape offers
  independent painted and sculpted finishes. The seventh built-in preset
  showcases Waves, a Bushy salt-and-pepper beard and a chevron mustache.
  AvatarPieces fits the sculpted styles. hair_test checks head weights,
  speech textures and saved looks across all four bases.

- Presets and 3D frames (2026-12-17, Codex). The Presets tab combines
  built-in characters with personal saves. Design retains the other Style
  controls. AvatarPieces builds three frame meshes, High part for Asmongold,
  Curls for Hasan and a gathered waist with drawcords for the sweatpants.
  hair_test covers frame geometry, both cuts and personal preset round trips.

- Creator accessories (2026-12-17, Codex). Three mustaches, four beards,
  three glasses styles and baggy sweatpants. Two new looks demonstrate
  the options. Avatar.cpp paints the face details and AvatarPieces.cpp fits
  the pants. hair_test checks speech, driver counts and saved looks.

- Facial animation (2026-12-17, Codex). The four avatar bases follow the
  view with their eyes and lift their brows on accented mumble syllables.
  FaceMotion.h and CharacterRenderer handle timing and texture updates.
  hair_test checks gaze, recovery, blinking and talking.

- Avatar faces (2026-12-17, Codex). Face now offers eight iris swaps and six
  more mouths. All 16 mouth designs follow soft and loud mumble sounds.
  AvatarFace.h holds the pixel patterns. hair_test checks poses and iris saves.

- Suit fit (2026-12-17, Codex). Jacket and shirt sleeves taper to the wrists.
  The raised collar follows the neck and meets the knot. AvatarPieces fits
  each shaped base. hair_test checks both arms and neck length extremes.

- Settings and Controls layout (2026-12-17, Claude; Eddie: "Lets fix all the settings menus and such to be more
  usable. Lets not delete or hide any features, just cleanup layout"). Nothing removed or hidden.
  - **Settings:** seven tabs (Game, Display, World, Nature, Light, Characters, Sound) instead of three. Graphics was
    one list of about 60 rows; its rows now sit under headings (Ground, Water, Sky, Grass, Trees, Shadow speed …).
    Rows show in the order they're written, so sliders and choices can share a group.
  - **The graphics preset** heads every graphics tab; it's the same setting.
  - **Help:** every row has a sentence saying what it does, shown above the buttons for the row under the mouse or
    the controller's focus.
  - **The panel** is solid, so the HUD no longer shows through. It's wider, and the tabs wrap on a narrow window.
    Render scale shows `x0.85` rather than a `%` the font can't draw.
  - **Controls:** a solid panel, headings with a rule, a scroll bar, and long action names fit (their key box
    narrows).
  - Script commands `controls <tab> [scroll]` (new) and `settings <tab> [scroll]` (tabs renumbered) open them for
    screenshots.
  - docs/engine/settings.md (new).

- Multiplayer pass, part 2 (2026-12-17, Claude; Eddie: "Fix the rest of the multiplayer issues"). On a server you
  can now talk to NPCs. The server holds the NPC for you and says its lines. Shopkeepers open their trade menu, and
  standing by them counts as their stall. You can also search dead bodies (their pack through the chest messages,
  `b<id>`), ride the ATV and use the hammer's Build tab, farms included. Your meals show on the HUD.
  - **The ATV:** the server's ATVs go to every client 20 times a second (Msg::Atvs). Getting on and off is a
    request (Op::Ride), and the riding controls go up with your input. The one you ride is predicted by your game and
    moved with your body's corrections (`ClientWorld::onCorrection`, `Simulation::atvMirror`). Others are drawn seated.
  - **The Build tab:** each edit is a line of text (src/game/PlanRequest.h) that runs the same at home and on the
    server (Op::Plan). Every client gets the plans when they change (Msg::Plans, `PlanManager::write` / `read`,
    block numbers translated).
  - **Admins:** server.toml `admins`, and `op` / `deop` in the server's console. An admin in Test Play can use the
    dev tools: the edits go to the server by block name (Msg::DevEdit, `DevTools::send`, 64³ voxels at most). They can
    also run give, tp, heal, mode, time, spawn, killall, roaming, portal and players from the game's console
    (Msg::Command, `ServerHost::command`). Your mode now comes with your pack.
  - **Talking:** Msg::Talk, `ServerHost::talk`.
  - **Tests:** net_test checks talking, a busy NPC, trading by the fisherman, searching a body, meals, the ATV (on,
    driving by the client's gas, off, out of reach), a plan without and with a hammer, out of reach and undone, dev
    edits and commands refused and then allowed for an admin.
  - Protocol version 16.
  - Still to do: the game's whole console on a server, and the camera spin near a gate (ROADMAP "Multiplayer").

- Multiplayer pass, part 1 (2026-12-17, Claude; Eddie: "address current multiplayer concerns. Make sure everything works on
  multiplayer"). On a server you can now cook at a pot, roast and field-craft at a fire, sell at the fish market, use
  your bank, buy and sell at traders, and fish, including lures, bait, chests and monsters on the line. The fish
  journal, the map and the character screen are in the pause menu there too, and a new look reaches the other players.
  Before, cooking and selling on a client seemed to work and then undid themselves, since the server refuses any client
  change to the pack. Fishing, the stations and those screens were switched off. Each is now a request the server
  checks (the station or water really there, the rod carried) and runs on its own copy:
  `WorldRequest::Op::Craft` / `Shop` / `Fish` (src/game/CraftRequest.h, ShopRequest.h, FishRequest.h). The bank, the
  journal, the lure and the bait come back with the pack (Msg::PlayerState). A new look goes up as Msg::Look. The
  dedicated server now loads fish.toml, traders.toml and recipes.toml. Protocol version 15: old clients and servers
  refuse each other. New page docs/engine/multiplayer.md (what runs where, every request, what works on a server).
  Tests: net_test (roasting, selling, banking, landing a fish, and the refusals away from a station or water).
  Still not on servers: talking to NPCs, searching bodies, the ATV, the Build tab (ROADMAP "Multiplayer").
  Also fixed: a server closed its worlds before the hosts that serve them (`RealmServer::closeAll` now drops the hosts
  first). That crashed the dedicated server at shutdown now and again, and net_test about one run in three.

- Tailored suit (2026-12-17, Codex). Style → Suit adds three jacket states,
  optional necktie and four colour channels on every modern base. AvatarPieces
  builds the garment. hair_test checks all six combinations on each body,
  including saved colours, cloth drivers and skin weights.

- Harbor shirt and Trail shorts (2026-12-17, Codex). Lowered the waistband,
  raised the shirt tails and fitted them around the shorts. Separate fabric
  shades preserve trim colours. hair_test checks the overlap on all four bases.

- Imported clothing (2026-12-17, Codex). Sailor crop, Sailor skirt, Harbor
  shirt and Trail shorts use extracted meshes with UV dye masks, joint binding
  and cloth drivers. See tools/avatars/extract_outfit.py and AvatarPieces.cpp.
  hair_test checks all four pairings per modern body and saved selections.

- Garment fitting (2026-12-17, Codex). Rebuilt jacket, sleeve and skirt
  contours from measured GLB sections. Adjusted shoulders, lapels, cargo seams
  and boot folds. AvatarPieces.cpp uses GarmentFit.h. hair_test covers joint
  weights and finite positions at slider extremes on all four modern bases.

- Short hairstyles (2026-12-17, Codex). Hair > Cut adds Crew fade, Rough crop, Side part, Quiff, Hawk and Curtains on every modern body. AvatarPieces shapes overlapping panels from crown to nape with staggered fringe tips and broken highlight bands. hair_test checks weights and saved choices.

- Hair library (2026-12-17, Codex). All 29 styles have shaped profiles on the
  four modern bases. Hair > Cut > Original keeps access to the imported meshes.
  Bald and the three standalone cuts are unchanged. F6 reloads haircuts.toml.
  AvatarPieces.cpp generates the meshes, CharacterRenderer.cpp animates them.
  See docs/engine/avatars.md and hair_test for geometry, rig and save checks.

- Sculpted hair and clothing silhouettes (2026-12-17, Codex). Hair > Cut adds
  Kite bob, Tide sweep and Reed fall. Library keeps earlier hairstyles. Updated
  Ember, Solstice and Volt. Jackets have narrower waist panels and folded lapels.
  Boot tops follow the calf and ankle. See AvatarPieces.cpp, hair_test and
  docs/engine/avatars.md.

- Avatar garment fit (2026-12-17, Codex). Joined the sleeves through the elbow,
  fitted cargo legs to one waistband, and blended the pleats into each stride.
  Long sleeves hide covered wrist and arm accessories. See AvatarPieces.cpp,
  docs/engine/avatars.md and hair_test.

- Material-driven clothing motion (2026-12-17, Codex). Pleats respond to thighs,
  loose jacket edges and cuffs lag behind motion and the split mantle uses the
  clothing registry. F6 reloads data/registry/clothing.toml. See AvatarPieces.cpp,
  CharacterRenderer.cpp, docs/engine/avatars.md and hair_test.

- Avatar clothing layers (2026-12-16, Codex). Character > Style > Layers adds ten
  dyeable cosmetic pieces across four independent slots. Try the four updated Looks.
  AvatarPieces.cpp fits them to the shaped skeleton. AvatarStyle.h appends four choices
  so earlier saves start with no extra layers. Tests in hair_test.cpp cover each piece,
  old looks, bounds and all four bases. See docs/engine/avatars.md.

- Death and respawning (2026-12-16, Claude; Eddie's rules: "we don't want to drop items yet. Players should have a
  30 second countdown and have an option to respawn now … If a player came through a portal and has not interacted
  with a bonfire, the player should respawn at the portal. Otherwise, they should have an option to choose the last
  bonfire or the last portal. The last bonfire can be a bonfire in any world unless the world was an instance that has
  been destroyed"; once the 30 s are up the body can't be revived, but nothing forces a respawn). Dying costs nothing.
  For 30 s a heal from someone else brings you back up where you lie; the new Rekindle spell (book_rekindle, item
  1416, in the Starter Island and player kits for new characters) heals everyone round its caster and revives a fallen friend. YOU DIED now has a Respawn menu
  (the talk box: the countdown, then "Too late to be revived"): the last portal (or the world's spawn if you never
  came through one), the last bonfire you rested at and the last bed you slept in (Eddie: "Beds should be a third
  option"), each in any world, unless its instance has closed. A
  bonfire in another world is a trip there (single player: the gate's fade; a server moves you and your client joins
  that world). All three are saved with the player. On servers too: resting at a bonfire or a bed is a request now
  (WorldRequest::Op::Rest), the server sends the menu (Msg::Respawn; network version 14) and takes the pick. The
  void (Mushroom Islands) is past reviving at once. Code: game/Respawn.h, Simulation::respawn(p, at) (no more 3 s
  automatic respawn), SpellSystem (heals reach a fallen player), main.cpp (deathOptions, respawnPick),
  ServerHost / RealmServer::respawnAt. Tests: respawn_test (new), net_test "dying" (a server, and a realm: a bonfire
  at home, dying in the crypt, back home), sim_test, sky_test. docs/engine/death-and-respawn.md (new).
  Script command `respawn [portal|bonfire|bed]`.
- Fix (2026-12-16, Claude): dungeon/StarterTiles.cpp's wall hash multiplied ints that can overflow (undefined
  behaviour; GCC warned once the code had its own .cpp). Now unsigned: the same walls, no warning.

- Engine code split into .cpp files (2026-12-16, Claude; Eddie hit "main.obj: fatal error LNK1430: invalid or corrupt
  COFF object" after Avatar Style). The engine was nearly all headers, so main.cpp compiled all of it and main.obj
  reached about 140 MB on MSVC. tools/outline_header.py (new) moved the function bodies of the 98 biggest headers
  (about 41,000 lines) into a .cpp beside each, leaving declarations and the small inline functions; nothing
  else changed. main.cpp's object went from 13.2 MB to 3.5 MB here (6,370 functions to 2,144), and changing one
  system now recompiles its .cpp rather than the whole game. 72 of the .cpp files are in voxelrpg_core (no OpenGL,
  GLFW or sound: the server and tests link them), 26 in the game. vendor/stb_image.cpp moved into the core (the
  avatars load images there). Headers that didn't compile on their own got their includes (npc/Encounters.h,
  ui/ItemIcon.h, render/PropRenderer.h). Docs: building-and-running.md "How the code is split into files",
  overview.md, AGENTS.md, HANDOFF rule 10, tools-and-tests.md. Housekeeping: HANDOFF's font rule (every ASCII
  character draws now) and Avatar Style marked done (Astra).

- The orchestrator (2026-12-16, Claude; Eddie: "I want an orchestrator setup so you can talk to chatgpt and later
  meshy and local agents"). Claude Code gets tools to ask other AIs: ChatGPT through the OpenAI API, local models
  through Ollama / LM Studio, and Meshy's text and image to 3D (downloads the .glb). Conversations are kept as
  threads. Agents and their roles are data in tools/orchestrator/agents.toml; keys in a git-ignored secrets.toml.
  tools/orchestrator/server.py (standard-library MCP server, started from .mcp.json); `--selftest`.
  docs/tools/orchestrator.md.

- Avatar Style (2026-12-16, Codex). The original body is now OG. The four modern bodies keep their
  meshes. Character → Style adds painted facial details, multicolour hair, fitted accessories, garment
  patterns and four example looks. Try loading just a favorite's hair, face or outfit. The preview has
  camera and lighting controls, plus undo and redo. Settings → Graphics → Avatar light retains Classic.
  See docs/engine/avatars.md, src/character/AvatarPieces.h, hair_test and tools/avatars/preview.py.

- Console Tab completion (2026-12-16, Claude; Eddie: "We should be able to press tab to auto complete and scroll
  through console commands"). Tab completes the command, then what it takes next: item, block, spell, NPC type, loot
  table, structure, particle and outline names, and the command's own words (give … player|dev, time noon, mode
  survival, blueprint place …). Several matches: Tab fills in what they share, then goes through them (Shift+Tab
  back). The matches and the command's usage show above the line while typing. PageUp/PageDown and the mouse wheel
  scroll back through the output. Read from each command's usage line (src/game/Completion.h;
  CommandRegistry::argList / complete), so new commands complete with nothing extra. New test: completion_test.
  Script command `console <tabs> <text>`. docs/tools/tools-and-tests.md "The console".

- Dev menu shows every item (2026-12-16, Claude; Eddie: "are all the items we created accessible from the dev menu …
  i am not seeing some food items"). 120 of the 377 items were on no page: all the food and drink (bread, pie, stews,
  roasted fish, beer, soda …), every fish and catch, bait and lures, the 16 spellbooks, the wooden shield, seeds and
  crops, coins, the wolf pelt, meat and bone, grave claws. New pages: Spellbooks, Shields & Charms, Food & Drink,
  Fishing, and Other (whatever no other page shows, so nothing new goes missing). The tabs wrap onto a second row.
  The pages are in src/game/DevMenuPages.h (ui/DevMenuScreen.h draws them). New test: dev_menu_test. Script
  command `devmenu <page>`. docs/tools/tools-and-tests.md "The dev menu".

- Hair that swings (2026-12-16, Claude; Eddie: "Okay try and put the bones in the hair"). Every avatar hairstyle on
  every base has bones down the hair that hangs free: long hair, side locks, ponytails, twin tails, braids swing,
  lag behind the head, fall when upside down (rolls) and settle back to the hairstyle's shape, and stay out of the
  head, neck, chest and shoulders. Made by tools/avatars/hair_bones.py (data/avatars/<id>/hair_bones.bin: chains
  per hairstyle, weights, linked neighbours, body spheres); swung by src/character/HairSim.h; drawn with the hair
  bones after the 23 joints (CharacterRenderer.h: uSkin[64], stepped once a frame, the other passes reuse it).
  Avatar.h loads the files (optional: without one the hair follows the head as before). New test: hair_test.
  docs/engine/avatars.md "Hair that swings".

- Avatar tops (2026-12-16, Claude; Eddie: "table the rough edges issue and put them in the game for all 4 models with
  color options"). The avatar Outfit tab gains a Top: T-shirt, Striped tee or Flannel, each on all four bases with
  colour presets (T-shirt 7, striped tee 6, flannel 6). They're draped, not skin-tight: the shirt hangs from the
  shoulders, chest and bust instead of following the skin back in, the sleeves flare, the flannel has long sleeves,
  a button strip, a shirt-tail hem and a collar. The skin under a shirt isn't drawn, nor the top of the shorts or
  skirt under it. Generated from each base's own body by tools/avatars/add_shirts.py (+ drape.py), run after
  export_avatars.py; the meshes are in each avatar.vav, the colour keys in wear_Tee/StripedTee/Flannel.png, the
  presets in avatars.toml. character/Avatar.h (avlook::TOPS, TOP_HIDE), Appearance avTop/avTopCol (look_avatar now
  15 numbers; older lines read as no top), render/CharacterRenderer.h, ui/CharacterScreen.h, docs/engine/avatars.md.
  Rough edges are tabled (ROADMAP "Avatars").

- SirLancelot hairstyles (2026-12-14, Claude; Eddie: "Here's another hair pack. Includes some male hair that we seem
  to be missing"). Eleven more hairstyles for the four avatars (Side-swept short, Rounded bob, Spiky side lock, Side
  ponytail, Shaggy short, Long waves, Low braids, Bowl cut, Very long, Short parted, Braided locks), pixel-baked like
  the others; 30 in all, Bald listed last. New men start in Short parted or Side-swept short. They're in their own
  files (data/avatars/<base>/hair_extra.vav, hair_VR*.png; free to use, privately and commercially, Eddie confirmed),
  and the game runs without them. character/Avatar.h (hair_extra.vav, hairChoices, starterHair), ui/CharacterScreen.h,
  tools/avatars/export_avatars.py, data/avatars/CREDITS.md, docs/engine/avatars.md.

- Avatar bust and butt (2026-12-14, Claude; Eddie: "would bust and butt sizes be editable with these models? Butt
  for all, if only the 2 support bust that's fine" … "For the chest, like the skeleton all models need that, but I'm
  talking specifically the female assets"). The avatar Body tab gains Butt (all four bases) and Bust (the Woman and
  Thick woman only); Chest is now the ribcage's size on every base. The rows sit closer so all fit. Avatar.h
  (rear points in prepare, kButt, kBust), Appearance avButt/avBust (look_avshape now 9 floats), ui/CharacterScreen.h;
  script command charturn for tests.

- Avatar proportions (2026-12-14, Claude; Eddie: "I don't see the body sliders in the character builder. We should
  be able to customize many proportions"). The avatar Body tab now has Height and 11 sliders: Shoulders, Chest,
  Waist, Hips, Arms, Legs, Arm length, Leg length, Torso length, Neck, Head. The skeleton is rebuilt from them
  (feet kept on the ground) and every mesh follows, clothes and hair included. Skin colour moved to the Face tab.
  character/Avatar.h (avatarShape, avatarMove), Appearance look_avshape, ui/CharacterScreen.h; docs/engine/avatars.md.

- Avatars: the character builder's four base models in the game (2026-12-14, Claude; Eddie: "throw our 4 new
  avatars into game available in the character creator. I think these new avatars will be our defaults"). A
  character can be the Woman, Thick woman, Young man or Buffed man (the creator's Body tab; Built keeps the old body);
  new characters start as the Woman. Each has the builder's 18 pixel-baked hairstyles (and bald), its pixel face
  sprites (25 eyes, 13 brows, 10 mouths, eye colour, lower lashes, blinking, talking mouths), painted underwear,
  legwear and jeans, shorts or a pleated skirt, leg warmers and four shoes, with colours. Skinned to its own 23
  bones, driven by the 15-bone body, so clips, the ragdoll and held items work unchanged. character/Avatar.h,
  render/CharacterRenderer.h (uploadAvatar, drawAvatar), Appearance look_avatar, ui/CharacterScreen.h;
  data/avatars/ (tools/avatars/export_avatars.py); docs/engine/avatars.md. Older looks read as the built body; the
  default character from before avatars gives way to the Woman. Also: the clothes refitted on the three new bases
  in the builder (leg warmers no longer balloon on the men, shoes scaled foot by foot, shorts pushed out of a bulge).

- Runes painted on (2026-12-13, Claude; Eddie: "the run can just be drawn ontop of the wolves model texture. It seems
  like they are made of voxels"). The rune wolves' runes are no longer raised voxel plates on the forehead: the shader
  paints the glyph onto the skin itself (render/CharacterRenderer.h monBody: from where each pixel is at rest, cell by
  cell, so it bends with the head and looks pixel-drawn like the rest). wolf_rune.vmon is now the wolf's own mesh
  with its forehead's faces tagged as the canvas and its eyes tagged (tools/import_monster.py `--runes`: no geometry
  added). The glyphs moved into the game (npc/NpcTypes.h `RUNE_GLYPHS`): a new rune is a new row of bits there, no
  re-import. Where on the model it goes: npcs.toml body `rune_at`, `rune_axes`, `rune_cell` (the wolf's forehead by
  default). wolf_test checks every glyph cell lands on the canvas.

- Every weapon's air set, and the wolves hunt (2026-12-13, Claude; Eddie: "air attacks with the new weapons seem to be
  incomplete. Wolves look good, but we should try to give them circle in hunting behavior. Our combat state should be
  able to help guide this").
  - **Air attacks for every melee weapon** (movesets.toml, each set's "its air set"): the axe, club and spear had no air
    light, and every weapon's air heavy was the sword's Plunge. Now each has its own: an air light (the martial staff,
    warhammer, greatsword and dagger a second one too: light again), going to its own plunge with heavy. The staff's
    Return Strike and **Pillar Drop**, the warhammer's Backswing and **Meteor Hammer** (guard crush), the greatsword's
    Air Cleave / Return Cleave / **Earthsplitter**, the axe's Air Chop / Splitting Drop, the club's Air Clout / Crashing
    Drop, the spear's Air Sweep / Skewer Drop, the dagger's Air Slice / Air Flick / Drop Stab.
  - **The plunge plays a clip** now (anim_map.toml `sword_plunge`: UAL2's Sword_GroundPound, every plunge's pose; it was
    the hand-keyed pose): the weapon raised as it drops, the slam on landing. The second air swings play
    Sword_Aerial_B.
  - **A plunge spends focus** like any heavy (game/CombatMoves.h beginAttack): the staff's Pillar Drop grows with it.
  - **Hunting** (npcs.toml style `"hunt"`, the wolves; NpcType `hunt`, `hunt_orbit`): the encounter gives each hunter a
    place on a ring round its prey (npc/Encounters.h `huntSpot`, `hold_dist` out: 24, the rune wolves 30), spaced evenly
    in the order they joined, the ring turning (`hunt_orbit` 0.45 rad/s, one way per prey) so the pack runs round you.
    One at a time holds the attack token and darts in (from the ring: a pounce, or runs in and bites), the next one up
    creeps in partway so you can see it coming, and after its swing it runs back out to the ring (npc/States.h:
    Circle keeps its moving place, Recover is a run back out). Hunters don't open with a pounce on the way in any more:
    they ring you first.
  - Tests: combat_test "every weapon's air set" (each weapon's chain, and air light then plunge hitting two),
    hit_test (every air attack plays a clip; a plunge's slam is the fastest after it hangs), wolf_test "the hunt" (four
    wolves: one at a time, back out after each turn, the ring turns, spread round) and the hop back started by hand.

- Wolf moves, packs, rune wolves and what wolves leave (2026-12-13, Claude; Eddie: "Lets expand their moveset ... they
  should spawn in packs. I also want a variant with a rune on its forehead that can cast spells ... a few sets of runes
  for different magic types. On cast, its eyes should glow the color of the rune/magic type", and "a pelt, 0-2 wolf
  meat, 0-1 bones. On the one with a sword, a low chance of dropping the sword"). docs/engine/combat.md "Monster moves".
  - **Swings picked by distance, and leaps** (npc/NpcTypes.h Swing `range`, `leap`, `hit_at = -1`; Simulation::swingTick
    springs the leap; npc/States.h picks a swing that suits the distance, and a **gap closer** (range min over 0) while
    running in or on its turn). The wolf: snap, a lunging bite, the **pounce** (from 18-34 away, a leap aimed to land a
    bite short of you, knocks you down) and a **hop back**. The Bladefang: its slashes, a **dash cut** that carries past
    you, a hop back.
  - **Packs**: npcs.toml `spawn_pack = { size, with, rest }` (NpcManager::spawnPack) and a new console command
    **`spawnpack <type> [distance]`** (Eddie: "Spawn command should just spawn one. I want a spawn pack option with at
    least 3 normal ones 1 blade, and the rest will randomly be another type"): a wolf pack is always 3 wolves and a
    Bladefang leading them, plus 1-3 rune wolves of random kinds (5-7 in all; `spawnpack wolf`, `wolf_blade` or any rune
    wolf make the same pack). `spawn` makes one each, as before. World spawns untouched (roaming.toml as before).
  - **Rune wolves** (wolf_rune.vmon: tools/import_monster.py `--runes` puts all four glyphs on the forehead, riding the
    Head bone, and tags the eyes, in each vertex's spare byte): Emberfang (fire: firebolts), Frostfang (frost: ice
    spikes, a frost nova up close), Stormfang (storm: spark fans), Mossfang (nature: spore clouds, bark skin).
    `body.rune` / `rune_color` pick the glyph shown (the shader hides the rest); it glows, and as one casts its eyes
    light up in the rune's colour and fade after (CharacterRenderer monBody, Npc::eyeGlow). They keep their distance
    (a snap and a hop back up close). Settings > Characters > **Rune glow**: Plain for painted runes and plain eyes.
  - **What wolves leave** (loot.toml `wolf`): a Wolf Pelt, 0-2 Wolf Meat (roast it at a fire: Roasted Wolf Meat, a
    meal), 0-1 Bone; the Bladefang the same and its iron sword now and then (12%, was 35%). New items 1970-1973 with
    icons (tools/gen_item_icons.py). Wolf meat isn't part of "the catch" at a fish market (game/Market.h isCatch).
  - Test: **wolf_test** (new: re-run CMake configure) — the types and clips, the rune model's tags and where the glyphs
    sit, pack sizes and shared homes, the pounce's flight and landing, the hop back, a rune wolf casting, the loot.

- Wolves and the Bladefang (2026-12-13, Claude; Eddie: "we need some more enemy variety. i think wolves? I want a
  variant with a sword in its mouth"). From Quaternius's Ultimate Animated Animal Pack (CC0; Eddie sent the pack:
  data/models/monsters/LICENSE_Quaternius_Animals.txt).
  - **Wolf** (npcs.toml `wolf`, wolf.vmon): a monster body playing the pack's clips (Idle, Walk, Gallop, Attack, the
    hit reactions, Death); bites as its swings (a quick one and a slower, harder one, the jaws furthest 0.38 s into
    Attack, measured from the clip). Hunts in packs (style "pack": two at a time, flanking slots), tracks you, a new
    faction `beasts` (factions.toml) that attacks on sight.
  - **Bladefang** (`wolf_blade`, wolf_blade.vmon): bigger and tougher, a sword held crosswise in its jaws, slashing
    wide with head swings (more reach and arc than a bite; a guard blocks it); 35% of the time its sword is still
    good (loot.toml wolf_blade).
  - **The sword in its jaws**: tools/import_monster.py `--hold` adds a held model (data/models/held/sword.vxm) to a
    monster's mesh, every voxel a box riding one bone (here Head; only faces open to the air).
  - **Where**: roaming.toml wolf_pack (woods and hills), wolf_pack_night (more, plains too, a Bladefang among them)
    and bladefang_pack (farther out). Console: `spawn wolf`, `spawn wolf_blade`.
  - Tests: monster_test reads both wolves (the sword riding the Head bone), roaming_test checks every group's biome
    names are real biomes.

- Mana (2026-12-13, Claude; Eddie: "We also should add a mana bar besides the stamina. Spells should [expend] mana
  by default. Mana should recover at about 1 per second by default. Very slowly. The energy drink should also restore
  mana"). docs/engine/combat.md "Mana".
  - Human::mana (100, combat::MAX_MANA), back at 1 a second (Human::manaRegen, combat::MANA_REGEN); the blue bar over
    the stamina bar (HudScreen drawMana; the meals' icons moved up over it); saved with the player; sent to its player
    in the snapshot (Protocol 13, with focus).
  - Spells cost mana: spells.toml `cost = { mana = … }` (all 16 converted from stamina; an old stamina-only cost is read
    as mana; a stamina cost can still be given beside it), a channel's or aura's drain is mana a second. Not enough
    mana: no cast and the bar flashes red (Human::manaShort). NPCs cast free (their drains still take stamina).
  - The Energy Drink gives back half your mana too (drink = { health, stamina, mana = 0.5 }; ItemInfo lists it); `heal`
    fills it.
  - Tests: magic_test "mana" (the cost, no cast without enough, back at ~1/s, the drink), farm_test (the drink's
    mana), the spell tests refill mana between casts.

- Focus for every weapon, weapons that grow, and the martial staff (2026-12-13, Claude; Eddie: "we need another
  combat set for staves. Would be great if we could get this one to feel a bit more wukong" ... "Maybe we need the
  focus system on all our weapons. Same with the charged weapon growing. I would just want a smash stance to begin.
  Let's just call this the martial staff for now and we may do something different with spells."). docs/engine/combat.md.
  - **Focus** (game/Combat.h FOCUS_*, Human::focus): a player's lights that land build it (a third of a pip each; a
    heavy that spent none a little; a perfect dodge a whole pip), up to three pips beside the stamina bar (HudScreen
    drawFocus). Any weapon's heavy (running heavies and next_heavy branches too; not a bow's draw, not NPCs) spends
    every whole pip as it starts: per pip +45% damage, +50% poise damage, +20% knock, longer hit-stop, and hyper armour
    from its start. Unspent, it holds 12 s, then drains.
  - **Weapons grow**: a focused heavy grows the weapon along its length, half again per pip (2.5x at three), a full
    charge 40% more; through the wind-up, held through the hit, drawn back after (AttackState::grow). Drawn grown
    (HeldModelDef::stretch, CharacterRenderer heldGrow) and hit grown (hitshape::weaponBoxes' grow, carried in
    BodyPoses), so its reach grows; no-model hits (fists) reach further by the same.
  - **Network**: the snapshot carries your focus (your HUD; it's built on the server, where hits are judged) and the
    pips each swing spent (everyone sees it grow). Protocol VERSION 13.
  - **The martial staff** (the quarterstaff, shown as "Martial Staff"; moveset `martial_staff`, attacks `ms_*`,
    replacing the old staff set): five quick strikes (Staff Strike, Backswing, Low Strike, the two-hit Whirl, Heaven
    Sweep), each able to branch into the Smash: the Smash stance, raised high and brought straight down, chargeable,
    spending the focus the strikes built. Running: Vaulting Strike and Leaping Smash; in the air: Air Strike and the
    plunge. Its clips are the sword's and warhammer's (anim_map ms_*).
  - Console: `focus [pips]`, `stance [0|1]`. Tests: combat_test "focus", hit_test "focus and the martial staff"
    (three landed strikes build a pip; the posed staff's Smash reaches 28 voxels, 48 with three pips).

- Vertical Slice 2 (2026-12-13, Claude; Eddie: "I think it may be worth implementing this now as vertical slice 2.
  Landmarks from the first map carry over. We should have an option to open the world normally or open the glimmer
  portal which should step through seeds and open a portal in the center of the glimmer. I think we'll make the
  glimmer portal an unlock in the future. Update the docs and make sure the in game map works.")
  - **The world** (world types `slice2` and `slice2_glimmer`; New World: "Slice 2", with a Start row: Beach or
    Glimmer portal): an island in the sea, the second slice's preview (tools/vertical_slice2_map.html) made real.
    worldgen/SliceChart2.h is the preview's generator ported line for line (the same random numbers, noise, sorting,
    heap order and 32-bit float rounding), so a seed is the same world in the game as in the preview: on 30 seeds
    every place, lake, road, river and the ground's heights (summed to three decimals) match. It builds in under a
    second. It fills the first slice's `slice::Chart` (with new fields: heights, sea, cliffs, rivers, trails, each
    section's biome), the lakes in the first slice's order (Lake 1, the big lake, the mystery lake, Lakes 2 and 3).
  - **The ground** (SliceGenerator version 2, `column2`): the chart's eroded heights with fine noise (more on the
    mountains), the sea at y 160 (`seaLevel`: the far view draws the ocean), sheer bare rock at the cliffs, lakes at
    their levels, rivers cut in 20 voxels wide with their water falling along them, gorge walls graded back up to 72
    voxels out, the water running downstream (`flowAt`), riparian banks; trails 18 wide (roads carry a `half` now).
    Each section's biome as the preview's (beach, plains along the first road, grassland, forest, maple forest,
    autumn uplands, foothills, low mountain, highland moor, mid and high mountain, snowy peaks, the big lake's
    plateau, the Hollow), its trees (pines in the hills) and top blocks by it.
  - **The places carry over**: the bonfires (the start's turned from the sea), the ATV park at landmark 1 (on fairly
    level ground), the bandit tower at landmark 2, posts at the rest and at the rare landmark, the fishing shack on
    the spawn beach facing the sea with its pier out over it and the fisherman. Fishing knows the sea, the rivers
    and each lake (SliceGenerator `waterKindAt`, `lakeKeyAt`).
  - **The Glimmer meadow** (island::Glimmer, appended; key `glimmer_meadow`): the rare landmark's section. Teal-tipped
    grass with a violet drift (biomes.toml) and two new flowers that glow, a teal bloom and a violet bell
    (blocks.toml glimmer_bloom 195, glimmer_bell 196; decorations.toml), lighting the meadow at night.
  - **The Glimmer portal start** (`slice2_glimmer`): the world's seed is the first one up from the one given whose
    world has a Glimmer meadow (`slice2::glimmerSeed`, saved as the world's seed; about one world in four has one),
    the gate home stands in the meadow's middle, and you arrive by it. To be an unlock later.
  - **The map**: the in-game map (ui/WorldMap.h `slice2Map`) and the New World preview draw the chart by biome, the
    sea by depth, cliffs, rivers, roads and trails, with the places marked (the Glimmer meadow in pink) and the
    lakes named; its Altitude, Biomes, Forest and Water layers from the columns.
  - Script: `newworld <name> <seed> slice2|slice2glimmer`; server.toml `new_world = "slice2"` / `"slice2_glimmer"`.
  - Test: slice2_test (the chart against the preview's numbers on two seeds; the ground; the places, the shack and
    pier by the sea; the Glimmer portal start).
  - The preview also gained (same day): the portal's road on to the fishing shack, and "Next with a rare landmark"
    (steps the seed until a world has one); the first slice's preview marks its desolate point.
- Field crafting at the bonfire, and the Can Lure (2026-12-12, Claude; Eddie: "I want another menu in the bonfire.
  Field crafting. I want to be able to make a basic lure from an empty can. This should be equipable on a fishing
  pole. Maybe double the bite chance. They should expire and be destroyed pretty quickly. Maybe after 20 bites.")
  - **Field crafting:** a row in the Rest menu at a fire (not a bed), opening the cooking pot's screen on
    recipes.toml station "field" with Make 1 / Make all (CookScreen takes a verb now). Closing it goes back to the
    Rest menu, as roasting does. Recipes so far: the Can Lure, from an Empty Can.
  - **The Can Lure** (items.toml can_lure, id 1965; model can_lure.vxm, a tin spoon on a wire): `lure = { bites = 20,
    wait = 0.5 }`. Right click one in hand to fit it to your rod (Player::fitLure; one on at a time, a new one tosses
    the old). While it's on, the wait for a bite is halved (fishing::Rod waitScale): about 4.5 s against 9.7 s on
    average in the test. Every bite wears it (Player::lureBite); after 20 it's gone ("your Can Lure is worn out").
    The waiting line shows "Can Lure: 17 bites left". Saved with the player (`lure=can_lure 17`). Local, like the
    fishing itself.
  - Tests: fishing_test "lures" (made from a can, fitted, the wait measured with and without, saved, worn out).
    Script: `restpick roast|craft|getup`.
  - **Cut Bait** (Eddie: "Bait from fish scraps is a good idea" / "I think bait should favor rare fish. I think a
    system for fish specific bait may be wanted later"): items.toml cut_bait (id 1966; model cut_bait.vxm), 3 cut at a
    fire from any small fish (recipes.toml cut_bait; the six panfish carry `tags = ["small_fish"]`, and a recipe's
    "any" now takes an item's tags as well as its cook_as). Right click it in hand to bait the hook (Player::bait);
    while you carry any, each bite takes one, and `bait = { uncommon = 1.5, rare = 2.5, legendary = 3 }` multiplies
    those rarities' chances (fishing::Table::pick's scale, Rod::rareScale). In the slice's big lake that doubles the
    uncommon-and-up bites (20% to 39% in the test). Stacks with a lure (bites sooner, and rarer). The waiting line
    shows how many are left; the last one says so. Saved with the player (`bait=cut_bait`). Fish-specific bait later:
    fish.toml's `family` is there for it. Test: fishing_test "bait".
- The iron warhammer; the texture pack found however it was unzipped (2026-12-12, Claude)
  - **The iron warhammer** (Eddie: "I think it may be a good idea to do a warhammer" / "Lets do plain iron. I may want
    to implement runes or something to apply an effect to the weapon in the future"): items.toml iron_warhammer (id
    1109; two hands, 5.5 kg, damage 17, blunt), model data/models/held/warhammer.vxm (tools/gen_held_models.py: a
    40-inch haft, a flat face and a spike), moveset "warhammer" on UAL heavy clips the sword doesn't use
    (Sword_Heavy_D, Sword_GroundPound, Sword_UpperCut) and a few it shares; strikes measured by the hammer's head
    (hit_test's profiler takes STRIKE_MODEL now). Light: Crushing Swing, Backhand, Overhead (drives back). Heavy
    after a light: Rising Smash (launches), Hammerfall, Earthshaker. Heavy from a stand: Hammerfall (charges,
    knocks down) > Earthshaker (a ring of shockwave: effect_arc 180, knocks down all round). Running: Shoulder Rush,
    Leaping Smash (held). Air: Air Swing, the plunge. Armour through the wind-ups.
  - **guard_crush** (a new attack field, movesets.toml): x the stamina blocking it costs, and above 1 lets
    (crush - 1) x 10% more of the damage through the guard (CombatHits). The hammer's are 2 to 3: blocking a light
    costs about 4x a sword light's stamina (with its weight) and lets twice the damage through (combat_test "guard
    crush").
  - **The Bandit Captain** fights with it now (was the Crypt Greatsword) and always drops it (loot.toml
    bandit_captain: the hammer and a stash's worth). Also in the Test Play kit. Tests: hit_test "the iron
    warhammer", its strike marks in "strike marks".
  - Runes later: an effect on the item (items.toml), as the Flaming Fist's burn is.
  - **The texture pack found however it was unzipped** (Eddie: "I can see the surface deformation, but still seems
    like low res textures"): his log said the 24 pictures weren't in data/textures/sunichawa/SeamlessPack1, so the
    detailed blocks fell back to their plain tiles (the depth still on). The game now looks up to 3 folders deep
    under data/textures/sunichawa for the pack (game/DetailedBlocks.h detailPackDir: Windows' Extract All adds a
    folder named after the zip), and the log says where it looked when it can't find it. build_test checks the
    layouts.
- Launching from Steam on Linux: play.sh (2026-12-12, Claude; Eddie: "I want a quick way to launch the current build
  from my steam on my linux device"). Add it to Steam as a Non-Steam Game; it goes to the repo root (the game reads
  data/ from there, also through a link), puts back the system's libraries over the Steam Runtime's, builds if
  there's no build, and runs build/bin/VoxelRPG. Launch Options --build (rebuild first) or --update (git pull,
  rebuild); a failed step shows a dialog (zenity / notify-send) and plays the last build; logs/launch.txt.
  BUILDING.txt: LINUX -> STEAM. Steam from Flathub (a sandbox: Browse hands it a copy of the script, no compiler or
  system libraries inside): play.sh sees /.flatpak-info and starts itself outside with `flatpak-spawn --host`
  (Steam needs `flatpak override --user --filesystem=<repo> --talk-name=org.freedesktop.Flatpak`); given only a
  copy, or not allowed out, it says what to do.
- The engine docs as a wiki (2026-12-12, Claude; Eddie: "I want to make an extensive wiki site for the way the engine
  works as good readable documentation" / "Implement the wiki")
  - **`docs/` laid out as a wiki**: a home page (`docs/index.md`) and sections: getting started, engine, world,
    rendering, data, tools, project. The three existing pages moved into them (`docs/rendering/lod.md`,
    `docs/world/dungeons.md`, `docs/project/handoff-history.md`; every reference in the code, data and notes follows).
  - **First pages**, written to be read: building and running; the engine overview (the layers, a frame, the rules,
    the folders, with a diagram); world generation (world types, columns, charts, biomes, streaming); rendering
    overview (voxel chunks and the far terrain, how a chunk becomes a mesh, the painted look, light, the texture
    units); trees (recipes, round trunks and bark, leaves and cards, the baked far pictures); grass and the painted
    ground (biome colours, blades and cards, ground patterns); the registries (every `data/registry` file); tools and
    tests; working on the docs.
  - **Read them** in Obsidian (open `docs/` as a vault), on GitHub, or as a website: `mkdocs.yml` at the repo root;
    `pip install zensical`, `zensical serve` (http://localhost:8000) or `zensical build` (`site/`). Zensical is the
    successor to Material for MkDocs (whose maintenance ended in November 2026) and reads the same file; Material for
    MkDocs still builds it too. Diagrams are Mermaid.
  - `.gitignore`: `.obsidian/` and `/site/`. AGENTS.md rule 8: a change that alters how a system works updates its page
    in the same change; standard Markdown links only; pictures in an `images/` folder beside the page.

- The Flaming Fist, trees thinning with height, the medium grass's height (2026-12-12, Claude)
  - **The Flaming Fist** (Eddie: "A flaming fist item. We should use our animations to create a melee combat set in
    the same style as our sword. Players should start with it on the starter Island from now on."): items.toml
    flaming_fist (id 1108), a weapon on the moveset "fist" in the sword's pattern, on UAL's melee clips. Light:
    Jab, Cross, Hook (drives back). Heavy after a light: Jab > Uppercut (launches), Cross > Knee Strike, Hook > Fire
    Kick (knocks down). Heavy from a stand: Blazing Haymaker (charges) > Knee Strike > Fire Kick. Air: Air Jab > Air
    Cross, either > Meteor Drop. Running: Dash Punch (tap), Flying Knee (held). Quicker and lighter than the sword,
    less a hit (damage 7, 0.6 kg). Every hit that lands sets the target burning (items.toml `burn = { dps, time }`:
    the fire spells' Burn status, fire resistance counts; SpellSystem::giveStatus) with fire sparks at the contact,
    and both fists flame while it's held (particles.toml fist_flame, at the posed wrists: Simulation::fists). Its
    model (data/models/held/flaming_fist.vxm, tools/gen_held_models.py) is a charred wrap with ember bands, only
    drawn: items.toml `hits = "reach"` keeps it out of the hits' poses (Simulation::handsOf forHits), so knees and
    kicks land by the moveset's reach and arc like punches. Strike marks measured by the striking bone (hit_test's
    STRIKE_BONE now takes knee_r/l and ankle_r/l; its mark check takes the fist's bones). In the Starter Island kit
    (loadout 2, the sword in 1) and the Test Play kit. Test: hit_test "the Flaming Fist" (a jab lands and burns,
    jab-heavy launches). Script: `attack light|heavy`.
  - **Trees from above** (Eddie: "We need to do the same thing with the trees too. From above and high up, they
    don't need full detail"): the leaf cards' reach and share count the eye's height over the treetops (OpenGLRenderer
    `treeLift`: the eye over the ground past 48, `cardDist`): high over a forest the cards thin as they do far off,
    and past the Card reach the crowns' blobs take over. Before, a section's box (128 tall) was the only height
    counted, so an eye over a forest in the same section counted as among the trees. The eye's height is now worked
    out with grass off too.
  - **The medium grass's height** (Eddie: "the medium distance grass probably needs some vertical lod as well"): the
    ground's grass-far colour (smooth.frag), the placed plants' sprites coming back (chunk.frag) and the facing
    pictures (chunk.vert) count the eye's height too, in step with the cards and blades (before, from high up the
    placed grass and flowers could vanish: the grass shader let them go, their sprites stayed hidden).
- The nearest grass in a circle, culled, and handed on with height (2026-12-12, Claude; Eddie: "The closest lod for grass is drawn in a
  square around the player. I think the effect would be more subtle if it was a circle. Circle might want to be twice
  the area of the square. Naturally, we need culling so grass out of view isn't drawn.")
  - **A circle:** every blade (the near map) now out to a circle, 83 voxels on Short and 115 on Full, twice the area of
    the old square (52 / 72 from the middle to a side); the mid map's fewer, wider blades from there on. Which map draws
    a voxel is decided by the middle of its mid cell, the same test on both sides: no seam, nothing drawn twice. The
    near map is 240 wide (was 160) to hold it.
  - **Culling:** both maps drawn in tiles of 8 x 8 cells; a tile out of view (the frustum, its height the span the map
    was read over, GrassField `scanY`) or wholly on the other side of the circle or past the reach is skipped. The tiles
    left are grouped by the most blades a cell can have at their nearest point (one draw each), their corners in a
    texture buffer (unit 22). Behind the camera nothing is drawn now (before: the whole square every frame).
  - **Height counts too** (Eddie: "Maybe near grass should start to be replaced with the far grass based on vertical
    distance as well?"): past an eye 24 over the ground under it, every grass distance (the blades' density and reach,
    the near circle, the cards' fade in and out, the distant grass's rings) is measured with the extra height as its
    vertical side. Rising, the near blades give way to the mid map's, those to the cards, the cards to the distant
    grass, as they do walking away. One height for the frame (OpenGLRenderer `grassLift`, from the ground under the eye:
    the near map, the mid map or the world's height map), so every border stays shared; a valley seen from a cliff top
    is still drawn as if near. The maps now read the ground further down (near 140, mid and cards 200: was 48 / 64 /
    88), so flying high in spectator no longer loses the near grass.
  - Where: OpenGLRenderer `drawGrass`, `nearBladeRadius`, `GRASS_TILE`, `grassLift`; shaders/grass.vert (`uTiles`,
    `uRingKind`, `uNearR`, `uGrassLift`), grasscard.vert, grassfar.vert; render/GrassField.h; main.cpp (the eye's height). docs/rendering/lod.md updated.
- Resting at bonfires, the hammer's material picker, the detailed blocks everywhere (2026-12-12, Claude; Eddie:
  "the material list, furniture and icons, switch the structures to new materials. Also do we have sitting or
  resting animations? I think we should have players hold interact to rest at a bonfire. While sitting, this is
  where they get the option to roast fish. Maybe in the future we may also add a menu to memorize spells").
  - **Resting:** hold E on a bonfire or bed (half a second; the label shows the hold filling,
    game/PlayerInteraction.h `restHold`). Healed and it's where you come back (as before); the body sits down
    facing it (UAL2's GroundSit_Enter, then GroundSit_Idle_Loop: its activity clip, as fishing's), the camera
    behind a shoulder looking down at you and the fire, no moving (PlayerController `seated`). Once sat: the Rest
    menu (ui/RestScreen.h, GameState::Rest, a panel on the right): **Roast fish** (the roast menu; closing it comes
    back to the Rest menu), **Get up** (or back, or jump: GroundSit_Exit). Being hit or dying stands you up at
    once. More things to do at a fire (memorising spells) are a Choice and a row in RestScreen::rows().
    main.cpp `rest`, sitDown / standUp / restFrame. Script: `rest` (as before) now sits.
  - **The material picker:** the hammer's pieces show each shape once, in the chosen material; a row of material
    swatches (block icons) over them picks it, its name under them (BuildTool::pieceMaterial by group; a family
    without that material shows its first). Walls went from 200 tiles to 10. StructureRegistry::materialName.
    Script: `buildgroup <group>`.
  - **Icons:** the detailed blocks' icons are corners of their pictures (render/DetailTextures.h's icon sheet;
    ui/ItemIcon.h), following Settings > Building textures. **Props and the hammer's ghost** draw their pictures too
    (PropRenderer, prop.frag). (Furniture pieces are pasted into the world as blocks: drawn like any wall.)
  - **The blueprints on the new materials:** the church (limestone, a grey ashlar foundation, blue shingles, pale
    flagstone floor), the cottage and the fishing shack (weathered boards, straw thatch, river stone), the family
    home (oak boards, herringbone floor, straw thatch), the workshop hut (cream plaster, oak boards), the longhouse
    (rubble stone, red shingles), the smithy (dark fieldstone, wood shingles, grey pavers), the storehouse (red
    brick, red shingles), the townhouse (cream plaster, blue shingles), the village square (grey ashlar). Doors and
    stairs have no materials: as they were. Both the pieces' names and the [[palette]] roles changed (a palette's
    fill/floor/roof/base/paint/inlay beats the piece's own material, so the palettes had to follow; beams, posts,
    doors, panels and glass kept theirs; the smithy keeps its log posts). The bandit tower: grey ashlar, grey pavers, weathered board treads, a
    river stone foundation; the pier's deck weathered boards (shack_test checks those).
- Detailed building blocks (2026-12-11, Claude; Eddie: the Sunichawa hand-painted textures "for the buildings
  made with the hammer", "new material blocks as we import these ... keep from overlapping anything that already
  exists", "a separate category in the dev menu", "Let's put them in the hammer").
  - **24 new blocks** (blocks.toml 171-194): stone (grey ashlar, rubble stone, limestone blocks, bluestone blocks,
    dark fieldstone, pale flagstone), brick (red, brown, dark, cream), plaster (cream, ochre, white), wood (weathered,
    oak, red boards, herringbone floor), roofs (red, blue, wood shingles, straw thatch), floors and foundations
    (grey pavers, cobble paving, river stone). data/registry/detailed.toml: each one's picture, the existing block it
    stands in for without it (`like`: its icon, the far view, props, and its faces when the pack isn't there), the
    voxels its picture covers (12 = 4 ft; the tall wall strips 12 x 36) and its depth.
  - **Their pictures:** the pack isn't in git (its terms: free in games, not to be re-shared as files);
    data/textures/sunichawa/ is git-ignored, BUILDING.txt says where to unzip it. The game reads them at start
    (render/DetailTextures.h): each scaled to 256 px into a mipmapped texture array (unit 20), its depth from its
    painted outlines (smoothed brightness, stretched: unit 21). Drawn on block faces (the mesher writes a tile code
    past the atlas's columns: layer y * 240 + x - 16; chunk.frag's detailed path, with Surface depth) and on roofs
    (RoofRenderer style 4: the painted shingles, lips down the slope).
  - **In the hammer:** each piece family's materials gain the detailed ones that fit (walls, doorways, windows,
    arches and gables: the stones, bricks, plasters and boards; timber, plinth and inlay walls theirs; floors the
    boards, herringbone, pavers, cobble and flagstone; roofs the shingles and thatch; foundations river stone, rubble,
    fieldstone, ashlar): 437 new pieces, named by the block ("Grey Ashlar Wall": StructureRegistry fillMaterial
    capitalises each word). The old materials are unchanged.
  - **Dev menu:** a Detailed Blocks tab (item category IC_DETAILED); the Blocks tab leaves them out.
  - **Settings > Building textures:** Detailed (default) / Plain (their `like` tiles). Script: `detailblocks 0|1`.
  - Test: build_test "the detailed blocks".
- Walking any way (2026-12-11, Claude; Eddie: "Can we try to do the sideways walk blending system?").
  - Bodies walk, jog and crouch the way they go, not only forward: the animator plays the two of a gait's 8
    clips either side of the way it moves against the way it means to face, weighted by how near (strafing with
    A / D and backing off with S, the body facing where the camera looks; NPCs circling you in a fight).
    anim_map.toml `[directions]`: each forward loop's 8 (ahead, then clockwise), UAL1 / UAL2's Walk, Jog, Crouch,
    Zombie_Walk and Zombie_Run; sprint has none (sideways it's the run's). Keyed by the forward clip, so an
    animation set (the zombie) finds its own. Measured: each clip goes the way its name says, each gait's are one
    length (the feet stay in step). The way is smoothed and read against where it means to face, not the body's
    turning yaw, so one facing where it goes turns round without backpedalling.
  - AnimMap::dirs / directions, CharacterAnimator `gait`, `way`; hit_test STRIDE_PROFILE prints the way each clip
    goes. Test: anim_test "walking any way".
- Surface depth (2026-12-11, Claude; Eddie: "Screenspace displacement mapping textures on our buildings. We may want
  to start creating new block textures so our change between our shaders and blocks are less jarring. Want to try
  to recreate the crimson desert look. Cheap voxel terrain, but make it look nice").
  - Settings > Surface depth: Flat / **On** (default) / High (in the graphics presets: CPU Flat, Recommended On,
    Real-time High). Parallax occlusion on block faces (chunk.frag): each pixel walks the view ray into the face
    against a height and shows the texture where it meets it; the same heights bend the face's light and shade the
    grooves; High also walks toward the sun for the stones' own shadows. Near only (to 44 voxels, docs/rendering/lod.md).
  - Which tiles and how deep (main.cpp, bits 12-15 of `uPaintClass`): built things deepest (brick, cobble, planks,
    slate, roof tiles, fieldstone, timber, logs, thatch), rock and plaster next, loose ground a little; never
    sprites, glass, lights, fluids, plants, leaves or what the shaders colour.
  - The heights: drawn ones from a pack's **heights.png** (beside atlas.png, the same layout; grey the height, a
    tile with any opaque pixel is drawn: render/AtlasTexture.h `loadHeights`), else guessed from the tile's colours
    (its brightness against its average; whichever of lighter and darker is the fewer pixels are the grooves:
    AtlasTexture `lightGrooves`). **tools/make_heights.py** draws a start from where each tile's mortar or gaps are
    (the mortar low, each stone bevelled up, stones a little uneven): jrpg's bricks, stone bricks, slate, planks,
    dark planks, herringbone, fieldstone, roof tiles and cobblestone, in data/resourcepacks/jrpg/heights.png. New
    block textures can come with their heights. Script: `relief 0|1|2`.
- The Restless Dead on the zombie clips (2026-12-09, Claude; Eddie: "Did we ever update the zombies to use the new
  animations?" ... "keep the zombies barehanded if that is what the animation is suited for").
  - **Bare hands:** npcs.toml `undead` holds `grave_claws` (items.toml 1964: no model in the hand, no category: not in menus or kits), moveset
    `claws` (movesets.toml): a two-handed rake (claws_scratch, Zombie_Scratch) and a lunging bite (claws_bite,
    Zombie_Bite: a stumble). Slow wind-ups and recoveries: the horde's threat is numbers. With no blade they hit by
    reach and arc (CombatHits.h). Strike marks from the hands' and the head's speed (hit_test `STRIKE_BONE`).
  - **Their own clips:** animation sets, anim_map.toml `[sets.<name>]`: a kind's own idle, walk, run, sprint,
    combat idle, reactions and speeds over the shared map (character/AnimMap.h `AnimSets`, `gAnimSets`); an NPC type
    picks one with `anim_set`. `[sets.zombie]`: Zombie_Idle_Loop, Zombie_Walk_Fwd_Loop (9.9 vox/s), Zombie_Run_Fwd_Loop
    (43). Speeds from the feet (hit_test `STRIDE_PROFILE`, scaled by the known walk and jog). Human::animSet → AnimInput
    `set`; CharacterAnimator plays a body's set (`map_`). Puppets on a server's clients get it too.
  - **Rising out of the ground:** a set's `spawn` clip (Zombie_Spawn). NpcManager::rise: the crypt's spawns
    (dungeon/Run.h), spawners (sim/Spawners.h) and the console's `spawn` start one rising (about 2.4 s); it can't act
    meanwhile (npc/Brain.h) and a hit stops it. Not NPCs loaded from a save. Not sent to a server's clients yet (their
    puppets just stand up).
  - Tests: anim_test "animation sets (the zombie)", npc_test "the Restless Dead".
- Linux build script (2026-12-09, Claude; Eddie, after building on his Zorin OS laptop: "lets have a build.sh and
  probably update our build text files for notes on how to run the other linux based commands"). `build.sh`: the
  Linux build.bat and package.bat (`./build.sh`, `tests`, `check` builds and runs every test, `package`, `clean`;
  `VOXELRPG_BUILD_DIR` for another folder). BUILDING.txt has a LINUX section (packages, run, server, tests,
  troubleshooting); AGENTS and HANDOFF point to it.
- Block colours from the shaders (2026-12-09, Claude; Eddie: "We may want to start creating new block textures so
  our change between our shaders and blocks are less jarring. Leaf and grass blocks may want to be in greyscale so
  color can be applied. Same with water so it can match the color of our shader").
  - Settings > Block colours: **Shaders** (default) / Textures (the plain way back). With Shaders, a grass block's
    top, its sides' turf, every leaf block and water keep only their tile's light and shade (each pixel's brightness
    against the tile's average), coloured as the shaders colour the rest: grass by the biomes' grass (paint.glsl
    `grassAt`, the same as the blades, the cards and the painted ground; with Ground look: Textured, the tile's own
    average), a grass side only where its picture is green (the earth below stays), leaves by their tile's average
    (as the leaf cards and crowns: red and yellow maples stay theirs), water by the waves' body colour.
  - So new textures for these can be drawn in greys: the shader only reads their light and shade. Tiles marked in
    main.cpp (with the paint classes, bits 8+ of `uPaintClass`): blocks named grass / *grass_block* / meadow / lawn,
    *leaves*, water. chunk.frag (cube faces; the smooth ground was painted already). Script: `blocktint 0|1`.
- Map layers (2026-12-09, Claude; Eddie: "what other map layers are available ... an altitude map, water flow map
  ... Biome maps"; "for worlds with simpler features the map can have substitutes ... No wind maps yet").
  - A row of buttons over the map: **Places** (the map as it was), **Altitude** (low to high, shaded, contour lines
    every 16/32/64 voxels by the land's range, the lowest and highest in feet), **Biomes** (flat colours, a key of
    the ones on this map), **Forest** (the generator's `forestCover`: open to deep woods), **Water** (still water by
    depth; running water by its speed from the generator's `flowAt`, with arrows the way it runs; the River Valley's
    river and streams stamped in by their width, arrows down the river). The Vertical Slice has no rivers: its
    Water layer is its lakes by depth, named. The places, the lakes' names and you are drawn over every layer.
  - Made from the world's own generator, column by column (128 x 128) when the map is first opened in a world
    (main.cpp logs "map: made in N ms"). worldmap::Layer / addLayers / sampleOf (ui/WorldMap.h); MapScreen setLayer.
    Script: `map 0 <layer>` (0 places, 1 altitude, 2 biomes, 3 forest, 4 water).
  - No wind layer: the wind is one over the whole world (render/Wind.h); a baked wind map is for later.
  - Fix (Eddie: "m key on the keyboard to open the map is buggy"): the M press that opened the map closed it again
    in the same frame (the gameplay keys run before the screens). `mapOpenedFrame` in main.cpp, as the inventory's I.
- Saving mid-run (2026-12-09, Claude; Eddie: "Saving mid run should be added next. The instance should only be
  destroyed if the timer runs out or if the player closes it, or by some kind of boss or world trigger").
  - **The bug:** an instance's id is "<portals.toml id>-<seed>", and `Realm::validId` allowed only letters, digits
    and '-': "vertical_slice-000007" and "river_valley-..." were refused when realm.dat was read, so a game saved
    inside the Vertical Slice or the River Valley lost the instance on opening (its folder left behind, a fresh
    one opened next time). '_' is allowed now. (The crypt's ids had no '_': it always kept.)
  - **Back where you were:** a game saved inside an open instance now opens back inside it, where you stood and
    facing the same way (PortalDirector::resume; main.cpp opens the main world, the realm's root, under the fade and
    goes straight back in). Before, you came out at the main world's gate. Everything in it stays as it was: the
    places built (the shack, the tower), who's dead, chests opened, its clock (which only runs while the game does).
  - **What ends an instance** (unchanged, now the only ways): its clock running out, closing it at a gate, a boss
    (dungeons), or a world's own trigger: `GameSession::finishInstance(why)` (new; for the golden pole and the
    like), which does what a boss does (the clock drops to portals.toml `after_boss`).
  - Test: portal_test "saved mid-run, opened again".
- The bandit tower (2026-12-08, Claude; Eddie: "make sure rooms in the tower have enough headroom for combat to not
  feel clunky. Other than that, we just need a decent challenge for players").
  - **The tower:** a cobblestone tower 24 ft square on landmark 2's site in the Vertical Slice (labelled "Bandit tower"
    on the map), its doorway turned toward the nearest road. Three rooms one over the other, each **20 ft (60 voxels)
    floor to ceiling** (a body is 18, a jump 15, a double jump 35, so a leap with a swing never hits the ceiling) and
    22 x 22 ft of open floor, lit by eight lantern posts in a ring (the middle left open); tall slit windows (4 x 10 ft) on the
    upper two, a 6 x 11 ft doorway. Stairs of plank treads up one wall of each room (3 voxels up and
    3 along each, under a gap in the floor above), on alternate walls, so each room is crossed to reach the next. A
    roof with a parapet and the captain's stash (bandit_stash).
  - **Its crew (11):** 3 bandits on the ground floor; 2 bandits and an archer on the second; a brute, a bandit and an
    archer on the third; the captain and an archer on the roof. New in npcs.toml: `bandit_archer` (short bow, keeps
    18-60 away, a bone dagger up close, 70 health), `bandit_brute` (iron axe and wooden shield, 170 health, armour),
    `bandit_captain` (crypt greatsword, 320 health, heavy poise, a battle cry, drops the stash table, 120 xp).
  - **Code:** GameSession::TowerPlan / towerPlan (the pieces: four stone foundations, 60-high stone walls, doorway and
    windows, slate floors with the stair gaps, plank treads, the parapet), planTower (where, which way), placeTower
    (clears trees and ground in its box, pastes, places the stash, spawns the crew; once, like the slice's other
    sites). SliceGenerator::TOWER_LANDMARK. Test: tests/shack_test.cpp (built; three floors; 60 of headroom in every
    room; every tread 3 up and open above; the doorway open; the crew of 11; the captain standing on the roof; once).
- The map (2026-12-08, Claude; Eddie: "We need a menu to open the map M on keyboard. Give a button in the inventory so
  we can access it from the controller. It should show where the player is on the map as well as landmarks. We should
  also have a tab in the map to show fish tables. We should use our world generator preview maps as a base").
  - **Opening it:** M (InputAction::Map, keyboard.toml `map`), or Map in the pause menu's buttons, which the
    inventory's left panel shows too (the pad's way: the inventory, then Map). M or Esc / B closes it (back to the
    game, or to the menu it came from). Script: `map [0|1]`.
  - **Map tab** (ui/MapScreen.h): the world from above, made once a world from its own generator (ui/WorldMap.h): the
    Vertical Slice and the River Valley from their charts (the New World previews, the valley's river and streams
    stamped in), the starter island from its preview, any other world sampled column by column (biome colours, water,
    hill shading). Its places marked and named (the slice: the gate home, the fishing shack, bonfires, the ATV park
    and landmarks 2-5, the lakes named), you as a red arrow the way you face, your x, z.
  - **Fish tab:** the waters down the left (the slice: its six lakes, the nearest picked; elsewhere: lake, river, sea
    …, the one you're at picked), what can come up in the one picked on the right, day or night, as the fish journal
    shows it (caught: name, count, the biggest; not yet: "???" and its hint; junk, chests and fish monsters last),
    with "n of m found". Your biome and the valley's climb count, so their own fish show.
- The fishing shack, its pier and the fisherman; fish monsters on the line (2026-12-08, Claude; Eddie: "design a
  fishing shack and pier to spawn along the starter lake. Put in a fisherman NPC type that opens the trade interface
  when interacting"; "use these quaternius assets to create some fish monsters. Having a small chance of fishing one
  of these guys up can be fun").
  - **The shack:** data/blueprints/fishing_shack.toml (the small cottage's plank walls and thatch, a barrel and a crate,
    a tackle box with a rod and torches; tags fishing / slice, so no village builds it). In the Vertical Slice it
    replaces the fish market at the shack's site (GameSession::placeShack): moved down the shore from the site by
    the ring road to 8 voxels short of the water, its door turned to the starter lake (the nearest of the four ways),
    seated on the ground there. Its place is built once, as before (sky.dat `slice`).
  - **The pier:** made in code as a blueprint of its own (placePier): one plank floor 4 ft wide at the shack's floor,
    from the door out 12 ft past the shore (at most 40 ft), the ground cut down under it (never filled), wood posts
    every 4 ft down to the ground or the lake's bed (the lake's water cleared from their boxes first: water blocks a
    piece). Seed 7: 42 voxels long, 8 posts.
  - **The fisherman** (npcs.toml `fisherman`, look `fisherman`: a straw hat): stands on the pier by the door. A new NPC
    field, `trader` (traders.toml id): talking to him opens that trade menu, not a chat (the menu lock holds him; a
    hit doesn't end it). He sells and buys as Tackle & Trade.
  - **Fish monsters:** the kit's two fish (tools/import_monster.py): Blob/Fish -> data/models/monsters/fishling.vmon,
    Big/Fish -> fishman.vmon. npcs.toml `fishling` (hops and bites, like a Mushnub; 40 health) and `fishman` (punches;
    150), a new faction The Deep (factions.toml), loot tables `fishling` / `fishman` (loot.toml). fish.toml
    `[[monster]]` entries (game/Fishing.h Catch::npc): reeled in like a fish, harder; landed, the NPC leaps out of
    the water at you (main.cpp give). In any lake, river, swamp or sea, the slice's lakes too: at the starter lake
    a fishling about 1 bite in 40, a fishman 1 in 125. In the journal as "monster_<npc>".
  - Tests: shack_test (new: re-run CMake configure): the shack, the pier over the water, the fisherman on it, once
    only. fishing_test: the monsters' shares, their NPC types and loot.
- Quicker leaf cards and crown blob (2026-12-08, Claude, while Eddie was away). The leaf cards read the leaves once
  into a grid and add up the 5 x 5 x 5 round each card in whole numbers (exactly the float sums of before), with no
  clamping inside the section: leafcards::build 25% fewer instructions. The crowns' blob walks its density by a row
  pointer and the corners' fixed offsets: crown::build 21% fewer. A column's meshing 11% fewer instructions in all
  (callgrind, stream_bench 2), 181 -> 153 ms by the clock here (a busy machine; STREAM_BENCH=plain: both the old
  way). leafcards::buildPlain kept as crown::buildPlain is: smooth_test checks the same bytes.
- Quicker forest meshes, Loading threads, plants facing you (2026-12-07, Claude; Eddie: "frames staying at 55 on the
  5060 while moving forward"; "We should do 1 and 2" (not building the hidden leaf cubes; fewer loading threads);
  "Medium distance grass and folliage doesn't have to be a crossed pair of billboards either. just 1 facing the
  camera").
  - The leaf cubes under cards, when nothing would draw them (dropCardLeaves), are no longer built and thrown away:
    the leaf cards and the crowns' blob are made first (they read only the voxels), and if a section has both, the
    cubes under them show no faces in the sweep (rowBits). Meshing a column 146 -> 115 ms (the worst 281 -> 208,
    stream_bench); smooth_test checks the mesh is the old one less those cubes, byte for byte.
  - Settings > Loading threads: Auto (the CPU's threads less 2, at most 6; was all but one, at most 8), 2, 4, 6, 8
    (settings.toml [view] load_threads, the count; 0 auto). Changes at once (WorldStreamer::setWorkers).
  - Settings > Plant pictures: Facing (default) / Crossed. The plants drawn as pictures (grass tufts, flowers, reeds,
    ferns) past the painted ones (or 48 voxels with Plants up close: Sprites) are one picture turned about the up
    axis to face you, as wide as the cross was across; the cross's other picture folds to nothing (chunk.vert;
    uPlantFacing). Near, reeds and ferns keep their cross. The grass cards already faced you.
  - Script commands plantfacing 0|1, plantpaint 0|1.
- Frame drops while streaming: forest meshes a sixth the size, background threads below the main one (2026-12-07,
  Claude; Eddie, with the slice on 8 workers: "Vast improvements. I am now getting some frame drops"; his log: a
  column's mesh 250-420 ms, the gap ahead 6-13 chunks).
  - A forest column's meshes were 31 MB, 25 MB of it the leaf cubes under the cards (3.4 million vertices), and with
    Leaf cubes near: Skipped, Far tree look: Blobs, Shadow trees: Blobs and Card reach: All (every preset) nothing
    ever draws them: the cards and the crowns' blob stand in, near, far and in the shadows. They were still built and
    uploaded, up to four columns a frame, and kept on the GPU (some GB at chunk distance 13 in forest). Now the
    mesher leaves them out where a section has its cards and blob (BlockRenderTable::dropCardLeaves; main.cpp
    dropCardLeaves(), the table rebuilt when any of the four settings changes): a forest column 5 MB.
  - Uploads stop at about 6 MB a frame (always one column): WorldStreamer::UPLOAD_BYTES_PER_FRAME.
  - The streamer's workers, the far view's and the terrain map's run a step below normal priority, so the main
    thread gets its frame first (app/Threads.h, .cpp: SetThreadPriority on Windows, a niceness of 5 on Linux).
  - stream_bench prints each column's upload size, by kind (STREAM_BENCH=keepcubes: as before).
- The slice streams on every worker (2026-12-07, Claude; Eddie: "running makes the low res world approach"; his
  log on the ATV in the Vertical Slice: "2 workers", a column's mesh 126-189 ms, 50-90 columns waiting, the nearest
  unmeshed column 3-5 chunks ahead at chunk distance 13). Walking through a portal, the streamer that had been
  loading the far side (2 workers: only enough to see through) became the world's main one and kept its 2, while
  the world left behind kept all 8. Now the count follows the role: WorldStreamer::setWorkers (more started as
  needed, the rest parked asleep), every worker for the world you're in, 2 for the one left (main.cpp switchFocus).
  stream_bench drive puts 7 workers at chunk distance 13 and top speed with every column 13 chunks ahead meshed.
- Chunk loading: a quicker crown blob, and a readout of how the streaming keeps up (2026-12-07, Claude; Eddie:
  "When running full speed along the path or on the atv, things pop in as i approach. Is there a way to make chunk
  loading faster?"). Measured (tests/stream_bench.cpp, a profile: six slice columns, Recommended look, -O3, this
  cloud's cores): generating a column 11 ms, its light 24 ms, its meshes 152 ms (forest 240-260), and the leaf crowns'
  soft blob was 42% of the meshing. crown::build now reads every leaf once into one grid and takes the 5 x 5 x 5
  counts as running sums, with no bounds checks: the same bytes (tests/smooth_test.cpp, fine and coarse, against
  crown::buildPlain, the old way), meshing 152 -> 135 ms a column. And `stream_bench drive [workers] [mesh ms]`
  rides the streamer's own order (world/StreamOrder.h) with made-up workers: at chunk distance 13 and the ATV's top
  speed, 7 workers keep every column within 13 chunks ahead meshed, 3 keep 8 ahead, 2 keep 5.7: the order keeps up
  on paper, so the pop Eddie sees needs his machine's numbers. The window title now shows a column's mesh time and
  the nearest unmeshed column ahead ("mesh 140 ms, gap ahead 12.0"), and moving faster than 30 voxels a second the
  log gets a line every 5 seconds ("stream: 140 vox/s, 7 workers, a column's mesh ... nearest unmeshed ahead ...
  (worst ...)"): WorldStreamer::stats. (Through std::cout: the first cut used printf, which reaches the console but
  not logs/game.txt.)
- Grass under the far trees (2026-12-07, Claude; Eddie: the far grass is "not rendering under the trees ... only in
  the furthest lod chunks"). The far terrain still drew a forest as a stand-in canopy: its ground raised 12 voxels
  and coloured toward its leaves, from before the far trees had crowns and pictures of their own. The distant grass
  sat under that. Now, where the far trees are drawn (Far forest: Crowns or Pictures, regions to step 32), the ground
  under them is the ground, shaded 12% at full cover; past them (step 64) and with Far forest off, the raised
  canopy as before (FarTerrain::buildRegion).
- Grass in the maple forest (2026-12-07, Claude; Eddie: "in the maple forest, I am not seeing any grass being
  drawn"). The forest floor is mostly grass (78% of it round the slice's middle) and had blades, but under leaves the
  blades and cards were drawn at half light on top of the shadow, darker than the ground they stand on, so they melted
  into it: now 0.85 under leaves (shaders/grass.vert, grasscard.vert vShade). Moss (painted as grass) grows blades as
  grass does, and leaf litter a sparse few poking through (a third of the blades, a third of the cards): kindAt 7,
  GrassField flags + 128 (render/GrassField.h; the plant number now read as flags mod 128 / 4).
  - The far trees' pictures checked against the real trees (each picture drawn over its tree, from three
    directions): they face the same way. Not changed; see HANDOFF.
- Distant grass behind far trees (2026-12-07, Claude; Eddie: "Distance grass in ontop of distance trees. Distance trees
  should be ontop of distant grass and cull grass behind them"). The distant grass was drawn with the world, after the
  far view's depth was cleared, so it covered the far trees' pictures and the far hills. Now in two halves by the far
  view's chunk mask (`FarTerrain::nearMaskTexture`, `worldChunks`): the cards past the voxel chunks are drawn inside
  the far view's pass with its projection and depth (main.cpp, before `glClear(GL_DEPTH_BUFFER_BIT)`), the cards over
  the voxel chunks with the world as before (`drawGrassDistant(style, tint, pass, projection, mask, chunks)`,
  shaders/grassfar.vert `uPass`; mask on texture unit 18). Without a far view, all in one pass as before.
- Distant grass, softer plains, cheaper grass colours (2026-12-07, Claude; Eddie: "we need to render grass in the far
  chunks like with the trees with some low res cards in the distance. Since we have noise dictating placement and
  color, it should be very easy and cheap", and on the review: do the plains' blue-green and the grass shader's cost first).
  - **Distant grass** (Settings > Graphics > **Grass distant: Off / Cards**, default Cards, off in CPU (low); settings
    `grass_distant`; script `grassdistant 0|1`): low cards (the grass cards' Kenney pictures, coloured by the biome
    grass) over every cell of the land whose top is grass, from where the grass cards thin out to 8 times their reach
    (1536 voxels on Short, 12 chunks; 2816 on Full). Nothing on the CPU: OpenGLRenderer `drawGrassDistant` draws rings
    round the camera on a grid fixed in the world, each ring's spacing double the last, a band of distance each
    (shaders/grassfar.vert). Each grid keeps a share of its cards so the number on screen falls smoothly as
    1 / distance² (no step at a ring's edge); a card is as wide as that spacing, as tall as the grass, a little taller
    far off. Where and how high: the world's height map (render/TerrainLight.h) now carries, beside the ground, whether
    each cell's top is grass (its second channel; biomecolors::grassyTop: grass / meadow / lawn blocks, not paths,
    not under water). About 115k instances on Short in a handful of draws; colours worked out only on the two corners a
    card's triangles take them from.
  - **The plains' B pair a softer sage** (biomes.toml `#578F6C`, `#ABCB9F`): the wet land's teal had spread over a
    third of the plains since the drifts became a biome pair, near cyan beside the yellow-green. The wet biomes keep it.
  - **The grass's colour gathered once** (paint.glsl `grassAt` → `grassGround`, `grassTip`): the biome map's four
    layers read with one border warp, the drift and the swells worked out once. A blade vertex was about 37 noise
    values and 10 map reads (each helper on its own, and the blades asked for the ground twice); now 8 and 4. The same
    for the grass cards, the painted plant sprites, the far colour (paintGrassFar) and the distant grass; the near
    ground mixes the far colour in only where it shows.
  - docs/rendering/lod.md: the distant grass, and the leaf cards' reach as it is now (All by default).
  - Tests: valley_test (the distant grass's map on the Vertical Slice: grass on the plains, none on roads or water),
    biome_colors_test (the plains drift to a sage, bluer than their A, not the wet land's teal).

- Dirt path roads (2026-12-07, Claude; Eddie: "create a dirt path block for our roads ... We need to create a new higher
  res texture for the ground. The paths currently look very flat" / "starting with scattered wear is fine. Brown dirt
  texture is fine as well").
  - **dirt_path** (blocks.toml id 170): packed brown dirt, smooth, dug up it's dirt. The Vertical Slice's roads and
    pads are it now (they were gravel and dirt in blotches: the gravel painted as grey rock).
  - **Ground patterns** (data/textures/ground.png from tools/gen_ground_textures.py, 256 px over 16 voxels: 16 px a
    voxel, the atlas's four times): the first, `path`, is scattered pebbles and small stones with dark rims, grit and
    hairline cracks. A smooth block takes one with `ground = "path"` (VoxelRegistry `ground`, GROUND_STYLES).
  - **Drawn** (shaders/smooth.frag `groundPattern`, painted look): the pattern's grey cut into 4 flat tones of the
    block's colour like the bark, the big lighter and darker worn patches laid over it from world noise (they never
    repeat as the tile would), and the light tilted by the pattern's slopes, so each stone has a lit and a shaded side.
    Texture unit 17. The tool also draws the block's tile into each resource pack's atlas (the textured look; tile
    14, 15 in default, darktest, jrpg: a tile no block or sprite uses).
  - **Settings > Ground detail: Patterns** (default) / **Plain** (the painted dirt colour, as before).
  - valley_test: dirt_path has the pattern, ground.png a square a pattern, the Slice's roads are dirt path (every
    dry point sampled along them).
  - Old saves keep the roads they already generated; new ground (and a new world) gets dirt path.

- Biomes' grass colours (2026-12-07, Claude; Eddie: "give biomes 2 sets of 2 colors for the grass. The base color and the
  tip color that the grass extends to. If we have a global noise map determine this color, we can potentially generate
  very far grass cheaply" / "The blue green drifts should be a biomes pair").
  - **data/registry/biomes.toml**: each biome two pairs, A and B, of a base (the painted ground, the blades' roots) and a
    tip; a [default] for every biome not listed and worlds without biomes (today's warm and cool greens). 30 biomes
    coloured: golden autumn uplands, warm maple forest, muted grey-blue Hollow, drier shrubland and moor, darker deep
    woods, greyer mountains; the blue-green pair on the plains (as before there) and the wet land (swamp, marsh,
    riparian, delta, the swampy beaches, hot springs).
  - **The blue-green drifts are a biome's B pair now**, not a layer of their own over every world; the slow noise that
    drifted warm to cool drifts A to B (shaders/paint.glsl `paintCool`), the sunny swells lean toward the tip.
  - **The world's grass map** (render/TerrainLight.h, render/BiomeColors.h): the biome of every cell of the light map
    (the generator's TerrainColumn eco, read with the heights, no extra pass), coloured from biomes.toml and softened
    across the borders (a box over 5 cells, and the borders wander a little in the shader), 4 layers on texture unit 16.
    The blades, the near ground, the grass cards, the painted plants and the far terrain all read the same two
    functions (`paintGrass`, `paintTip`), so the far land matches the near grass in every biome, for no more than four
    texture reads.
  - **Settings > Grass colours: Biomes** (default) / **One palette** (the [default]'s everywhere). Editing
    biomes.toml needs no re-bake: the registries' reload re-colours the map.
  - The other agent's area (the grass, the painted ground and their shaders) is Claude's now (Eddie: "Takeover the
    other agents work"; HANDOFF).
  - biome_colors_test: the file reads; every biome it names exists; tips lighter than bases; the wet biomes' and the
    plains' B pair is the blue-green; the Vertical Slice, the Island and the Valley each have biomes of their own
    colours over their land; One palette is the default everywhere; a border fades over several cells.

- Far trees as pictures (2026-12-07, Claude; Eddie: "a tool to generate low res sprites at multiple angles from our
  rendered tree models with textures ... separately with the leaves" / "It can be one card, but two images. The low res
  trunk under the low res leaves").
  - **A baking tool** (tests/tree_impostors.cpp, render/ImpostorBake.h): every tree kind the generator grows (40 now: the
    built-in four and each variant of each decorations.toml [[tree]]) drawn on the CPU from a 6 x 6 dome of views, from
    the side round to straight down. Each view is two pictures: the trunk (32 px, the round tubes with their bark
    pattern, or a built-in tree's logs) and the leaves (64 px, the game's own leaf cards over a dark core). A pixel keeps
    whether it's drawn, its tone (bark 0-3, leaves dark / light), its leaf block, its depth and its normal, not a colour.
    Writes data/textures/tree_impostors_leaves.png, tree_impostors_trunks.png (about 6 MB) and tree_impostors.toml.
    Re-run it after changing trees, bark or leaf clusters (about 6 s); `--pack <name>` bakes a resource pack's own from
    its bark.png / leaf_cards.png, and the game takes a pack's pictures first (ResourcePackManager::textureFile);
    `--only <kind>` writes previews.
  - **One card a tree** (render/TreeImpostors.h, shaders/impostor.*): turned to the camera, the three nearest views
    blended, the leaves drawn over the trunk (the trunk only where it's clearly in front), so a tree seen from above is
    leaves, not a bare trunk. Lit live: the tones of the tree's bark colour (decorations.toml) and of its leaf block's
    colour, facing the sun from each pixel's normal, the same light, shade, fog and seam haze as the far ground.
  - **Settings > Far forest: Pictures** (new default) / Crowns (the double cones, as before) / Flat. FarTerrain `trees`
    asks for a card per tree, every other one past step 16 as before; hidden where the chunk is drawn from voxels. A
    kind without pictures (a new tree not baked yet) draws its crown; a dead snag now shows its trunk far off.
  - **Leaf cards out to the far trees** (Eddie: "for these medium distance ones, we see the blobs, but they look bad
    without the cards ontop"): Settings > Card reach gains **All** (new default; 150 / 220 / 300 as before), every
    voxel chunk out to where the pictures take over (OpenGLRenderer `cardRange`). Past 300 the cards keep thinning as
    the trees shrink on screen (half at 300 → a quarter at 600, never under 15%: `cardShare`), only the crown's outer,
    lit cards are drawn there and each card's leaves a little fuller (shaders/leaves.frag), so the blob under them is
    covered by the bright leaves. The colours are unchanged: the blob keeps its leaf block's colour, the cards' tint.
    The sun's maps keep cards to 300 (`shadowCardRange`).
  - impostor_test: the dome's views map both ways; every kind seen from every view; from above the leaves cover more
    than the trunk; a snag has no leaves; the pictures in data/textures match the trees as they are now (else "run
    tree_impostors"); the island and the vertical slice grow no kind without pictures.
    And the cards turn the right way (Eddie: "I am not sure they are being rotated the right way"): five trees that
    lean or spread one way, each drawn straight from four ways between the baked views (`bake`'s probe), against the
    views blended as shaders/impostor.frag does: the true way overlaps best every time (0.76-0.95), better than the
    shader's picture mirrored or seen from the other side. Trees are never turned when planted (each variant is its
    own kind, stamped as it is), so there's no rotation to record.

- Bark textures (2026-12-06, Claude; Eddie: "Textures are needed for trees now. We should use 2 or 4 tone textures and
  set colors like with the leaves").
  - **Five grey bark patterns** (tools/gen_bark_textures.py → data/textures/bark.png, 128 px a tile, wrapping both
    ways): furrowed (oak, maple, willow), birch (pale with dark dashes), smooth (aspen, red maple), plated (cypress,
    pine), charred (the burnt snag). world/TreeSkeleton.h `BARK_STYLES` keeps their order.
  - **Cut into 2 or 4 flat tones and tinted** (shaders/smooth.frag `paintedBark`, `barkTone`): the grey picks the tone,
    crisp at any distance (each step one pixel wide), and the tone scales the tree's bark colour, as the leaf cards
    are tinted with their leaves'. With Ground look: Painted; Textured keeps the log's atlas tile.
  - **Set per tree, like the leaves** (decorations.toml `bark`, `bark_color`, `bark_tones`; every [[tree]] has one
    now), else the log block's (blocks.toml `bark`, `color`). Birch defaults to 2 tones, the rest 4.
  - **Wrapped round and along the tube** (render/TubeMesher.h): one tile every 8 voxels (`BARK_TILE`) along the trunk
    and a whole number of tiles round it (no seam); a ring has a repeated last vertex so the pattern runs on round.
    Each vertex brings its place, tint and pattern in the slot weights the ground uses (a tube has none). The
    patterns are on texture unit 12 during the world's solids (the water's reflection takes it later).
  - Under a crown the leaves tint the sky's light green (meant for the ground in their shade): on bark it's mostly
    greyed so the bark keeps its colour, and a trunk takes at least a little sky light (not black in deep shade).
  - smooth_test: each bark vertex carries its tile, pattern, tones and tint; the sugar maple's bark as
    decorations.toml sets it.

- Round trunks from the trees' recipes (2026-12-06, Claude; Eddie: "Doesn't really look good is there a particular method
  or shader that may give a better result" / "New tube method then"). The tubes are no longer guessed back out of the
  log voxels (a jittery copy of the tree: knobs, pinches, flat facets); they're built from the rods every recipe draws its
  wood with.
  - **The rods** (world/Decorations.h `decor::Limb`, `ShapeBuilder::beginLimb / endLimb`): every `limb()` a recipe draws
    is kept with the voxels it filled; the willow's and cypress's trunks (a rod a layer), the willow's boughs, cypress
    knees, mangrove aerial roots and fallen logs are rods too.
  - **The skeleton** (world/TreeSkeleton.h, built once per tree kind in TerrainGenerator): rods that run end to start
    join into lines, cut every voxel and eased (the trunk's wander and a branch's kinks become curves), rings every
    ~1.25 voxels turned without twisting, 6-16 sides a line; a free end gets a cone unless it's inside another rod or
    the ground.
  - **In the world** (ChunkMesher::treeTrunks, render/TubeMesher.h): `TerrainGenerator::treesNear` gives the trees
    (and wooden decorations) grown near a column (WorldStreamer `treesAt`, set in main.cpp beside `flowAt`). A rod with
    none of its voxels turned to air is whole: its voxels are hidden and its tube drawn; a chopped rod's voxels, and
    any log no tree grew (something built), are drawn as cubes; where a whole rod meets a chopped one, a flat cap. A
    piece is drawn by the section its first ring is in, from the skeleton alone, so there are no seams. The old tracer
    (log groups, leaf and foot tests) is gone.
  - smooth_test: the sugar maple drawn from its rods with no log left as cubes but a log wall, every log a cube when no
    trees are known, every bark triangle facing out, a chopped rod's logs as cubes and the rest round, a tree over a
    section border drawn once, every tree kind's lines turning smoothly; on real Slice and valley columns 6599 logs
    under tubes and 1 left as a cube.

- Round trunks, fixes (2026-12-04 evening, Claude; Eddie: "Some look inside out. Some are glitching voxels. The dead
  trees aren't updated.")
  - **Inside out**: every tube was wound the wrong way round, and the smooth mesh is drawn with back faces culled, so
    you saw each trunk's far inside wall. Now wound outward (a test checks every bark triangle faces out, in the
    synthetic trees and the real Slice ones).
  - **Seams**: a piece's two rings are zipped by angle (render/TubeMesher.h `zip`), so rings of different sides or
    turns join without a twist; a ring's sides come from its own node's thickness and its start from the way it faces
    only, so every piece meeting at a node, in either section across a border, draws the same ring there (before, the
    sides were the thickest part's of the tree each section could see, and two sections could disagree).
  - **Bare trees go round** (snags, dead trees): a group of logs with no leaves on it is a tree when it stands like
    one: at least 5 logs tall, its foot one squarish patch up to 8 across, half of it or more on the ground (a dead
    tree on a slope overhangs a little) (ChunkMesher::traceLogs). A log wall (its foot a long line) or a pile of logs
    still stays cubes. Sampling every 7th Slice column (324 columns, 2.1M logs): none left as cubes. Two neighbouring sections never disagree about a log (checked over 3 x 3 column blocks).
  - **Bark drawn as grass or moss** (the "glitching" trees): the bark took one of the section's 8 ground material
    slots, and where the ground was varied enough to fill them it fell back to a ground slot, so a trunk came out in
    that ground's texture. Now each tube vertex carries its own bark tile (SmoothVertex `pad2`, attribute 5,
    smooth.vert `vBark`) and takes no slot at all.
  - **Thick branches**: a branch two or more voxels thick was a node a voxel, a bundle of thin tubes and tips. Now each
    branch voxel is cut across the way its branch runs (the axis its neighbours within 2 spread along most) and each
    cut is one node as thick as its area (a big cut in pieces on a grid of 4, so two sections cut alike). A layer of
    trunk with a branch leaving it keeps its core (a log straight over or under) as the trunk's node. A branch leaving
    a trunk or fork starts at its own thickness (no horn flaring out of the trunk), and a ring at a sharp bend faces
    along the piece, not across it.
  - `ChunkMesher::trunkChoice` (tests): how many of a section's logs go round and how many stay cubes.
  - Painted bark (2026-12-06, Eddie: "Trees still look very bad"): the bark tile's own light and dark tones smeared
    into streaks up the trunk (a 4 x 4 mip of the tile, stretched), instead of its flat average, which read as a black
    silhouette in a crown's shade (smooth.frag `paintedBark`).

- Round trunks (2026-12-04, Claude; Eddie: "we discussed creating tube structures to render the tree trunks in a less
  blocky way" / "Lets do it"). Settings > Trunks: Round (new, the default) / Cubes (as before); settings.toml `trunks`.
  - **The trees' logs traced into tubes** (render/TubeMesher.h): each layer's trunk logs (a log over or under them) in a
    compact cluster (1 x 1 up to 8 x 8) are one node as thick as their area; a branch's logs a node each; nodes joined
    where their voxels touch, the stair steps smoothed out of the chains, then a tapered tube along each joint (6-16
    sides by thickness), the rings turned along the chain so the pieces meet, a small cone at a branch's tip and the
    trunk's foot sunk into the ground. Logs stay voxels: chopping, collision and light are unchanged; a chop remeshes.
  - **Drawn as the smooth ground is**: into the section's smooth mesh as a bark slot (lit, shadowed, occluded the same).
    With Ground look: Painted the bark is painted in two tones of its log's colour, soft streaks running up the trunk
    (smooth.frag `paintedBark`; Eddie: "use 2 tones for the tree trunks like with the rest of the terrain");
    Textured, its tile as the cubes have it. The smooth ground runs on under a trunk (a round log
    counts as open to it) and the neighbours' faces show against it.
  - **Trees only**: the logs of the 27 sections round a section are grouped where they touch; a group with a leaf block
    against it goes round, anything else (a log wall, a stack of logs) stays cubes (ChunkMesher::traceLogs, each log
    block's cube twin). A tree without leaves (a dead or burnt one) stays cubes too. A tree across a section border is
    drawn once: each piece by the section its lower end is in.
  - Fixed the same day (Eddie's shot: "Doesn't exactly look like the skin is pasted cleanly"): a big tree's trunk
    (5 or 6 voxels across) was past the one-node size, so it was drawn as a lattice of thin tubes, one a voxel (now up
    to 8 x 8 is one node, 12 or 16 sides); a knob on the bark joined the trunk's layer and made it bulge (now only a
    voxel that goes on up or down, straight or one over, counts as trunk, and the thickness is smoothed along it like
    the line); three logs touching at a branch's step made three tubes over each other (now the longest join goes); a
    piece's two rings could start a quarter turn apart where the trunk's lean crossed a threshold (twisted pieces,
    crossed shading; now each tree's ring start is carried from node to node, and a tree's rings all have as many
    sides). The Slice column measured went from 112k bark triangles to 5k.
  - smooth_test: the real Slice and valley trees round, no piece twisted (a leaning trunk too); the bark is in the smooth mesh with no log cube faces, a leafless log wall stays cubes, every bark
    vertex within 1.2 voxels of a log, a tree over a section border drawn once in two halves, the ground under it.

- The ATV park (2026-12-04, Claude; Eddie: "the ATV track is effectively supposed to be an in game toy ... a play
  area", "a uniform lot is best", "You think you can draw a test track for me in the browser?", "Your default layout is
  probably fine for first test", "Yeah why don't you build this").
  - **In the Vertical Slice, by landmark 1** (the first by road, now the ATV park's place, no post): a fenced 640 x 448
    voxel dirt lot (5 x 3.5 chunks) with a gate facing the road and a driveway to it: three kickers, a big gap jump, a
    tabletop, three banked berms, whoops, a bowl, a hill climb, a pond, a mud pit and hay bales. worldgen/AtvPark.h
    (the shapes, the fence and bales), placed by worldgen/SliceChart.h (`park`: a clear rectangle within 24 samples of
    landmark 1, its gate within 8 of a road, no road, water, shore, mountain or Hollow in it or round it; the shack and
    bonfires kept out of it) and built by worldgen/SliceGenerator.h (the lot levelled at the ground's average, the
    pieces shaped into the columns, its edges graded like a pad's, the driveway, the fence and bales stamped with the
    chunks: `carveSection` / `partsTop`; no trees, bushes or plants on it). A new slice world picks it up.
  - **The layout is data:** data/registry/atv_park.toml, written by **tools/atv_park.html** (the "ATV park planner"
    artifact): drag the pieces on a plan, see them in 3D, every jump flown at its design speed and 10% either side
    (smooth / firm / hard / short / no air), "Fit" sizes a gap or a tabletop's deck to land a third of the way down its
    landing; Copy TOML into the file. Block names (`ground`, `mud`, `post`, `rail`, `bale`) in its `[lot]`.
  - **The jumps match the real ATV:** first flights showed the planner's point-mass sums were far off (a 4-high kicker is
    soaked up by the springs: no air at any speed; the chassis leaves at about four fifths of the lip's angle; nothing
    flies under about 55% speed; a tabletop's deck pushes it on further than a kicker's drop). So the planner and
    AtvPark.h fly each jump from a table of measured takeoffs (atvpark `CAL_K` kickers and gaps, `CAL_D` tabletops; lip
    heights 4-20, angles 18-30, speeds 40-100%), each fitted to where the real ATV landed. The sample's kickers are now
    6-7 high at 60%, the gap 12 high at 80%, the tabletop 10 high at 65%.
  - Tests: atv_test flies every jump in atv_park.toml with sim/Atv.h at its design speed (lands unhurt, on its wheels,
    within 20% of the planner: now 1-7%; `PARK_CAL=1 atv_test` re-measures the takeoff tables); valley_test (the park on
    eight seeds, clear and facing a road; on seed 7 the lot level, each piece shaped into the ground, the pond holding
    water, a dry stepless driveway onto the road, no trees in it).
  - Existing slice worlds keep their land; make a new one to see the park (the places' order in sky.dat changed: landmark
    1's post is gone).
- Loading, round two, and the far view (2026-12-04, Claude; Eddie: "Do the rest of the loading work we discussed then
  go ahead and do 2 and 3").
  - **The light bake only as high as anything is built** (world/LightBake.h): the cells above the highest section with
    a block in it (any of the nine columns) are open sky at full light and are no longer cleared, walked or stored;
    the same light out (smooth_test compares, Baker::fullHeight). About 40% quicker.
  - **The face sweep 64 voxels at a time** (render/Mesher.h): the padded volume as bit rows (drawable, opaque, smooth,
    cube); a face is only looked at where a drawable block meets one that isn't opaque, or a cube meets smooth
    ground, so the exact per-voxel test runs only there. The same meshes byte for byte (smooth_test, with
    ChunkMesher::plainSweep). `_BitScanForward64` on MSVC (intrin.h, not windows.h).
  - **Far forests have trees** (render/FarTerrain.h trees; TerrainGenerator::farTree): every tree the generator would
    plant, as a six-sided double cone in its leaves' colour, near and middle regions every tree, the step-32 ones
    every other a little bigger, past that the canopy's colour as before. The canopy's raised colour sits lower under
    them. They sway with the far forest's gusts and sink with the ground under voxel chunks. Settings > Far forest:
    Trees (new) / Flat (as before).
  - **The grass seen far off** (shaders/paint.glsl paintGrassFar): the ground with the blades over it as they come to at
    a distance. The far land's grass takes it (far.frag), and the near ground takes it on as the grass cards thin out
    (smooth.frag uGrassFar, from 70% of the cards' reach to its end), so the grass doesn't change colour where the far
    view begins. Settings > Grass far off: Grass (new) / Ground (as before: its ground's paint, darker far off).
  - Measured (a column, -O3, 3 cores; generate + light + mesh), from before today's loading work to now: island 369 ->
    305 ms, valley 163 -> 131, slice 134 -> 81.
  - **No leaf voxels past the cards** (Eddie: "At a middle distance, the tree leaf voxels show up ... They should be drawn
    as voxels with a setting on. But generally not"): Settings > Far trees is now Blobs by default and in every
    graphics preset (Leaf voxels kept as the choice); its key in settings.toml is renamed `far_tree_look`, so a saved
    `far_trees = 0` no longer keeps the voxels. (A tree with too thin a crown for a blob still shows its leaf blocks.)
  - Script `set far_forest|grass_far_look <n>` for before / after shots. valley_test: the slice's far trees (12758
    sampled, nearly all with leaves, most of them maples); smooth_test: the light the same and quicker.

- A quicker mesher (2026-12-04, Claude; Eddie: "We should just optimize the slow loads"). Profiled first: the
  smooth ground's 5x5x5 sums and buried rock were most of a column's mesh time.
  - **Running sums** for the smooth ground's density (render/SmoothMesher.h): each sum along a line takes the next
    voxel in and the last one out instead of adding up all 2R + 1 again; the up sums a whole layer at a time from the
    one below. The same numbers exactly. A section all solid or all open round about (deep rock, open sky) skips the
    sums: its density is the same everywhere.
  - **Buried sections skipped** (render/Mesher.h ChunkMesher::buried): every voxel opaque and every voxel the cubes or
    the smooth ground would look at round it opaque too: no face shows and no skin is near, so nothing is built. Deep
    rock had cost 33-46 ms a section for no triangles; now a millisecond or two.
  - Measured (a column, -O3, 3 cores): mesh island 270 -> 196 ms, valley 99 -> 68, slice 95 -> 63; generate + light +
    mesh island 369 -> 297 ms, valley 163 -> 136, slice 134 -> 105.
  - smooth_test meshes every section of four real columns (the valley's and the slice's) both the quick way and the
    old way (ChunkMesher::skipBuried off, smooth::Mesher::plainSums on: kept for that) and finds them the same byte
    for byte.

- Streaming ahead of the ATV (2026-12-04, Claude; Eddie: "it is easy to get to an unloaded chunk and be stalled or
  going over unrendered terrain on the ATV"; "run fixes 1 and 2").
  - **Measured first:** a chunk column costs 7-45 ms to generate but 100-375 ms to light and mesh (island 418 ms in
    all, valley 223, slice 139; -O3, 3 cores), and the ATV crosses a chunk in under a second. A faster language
    wouldn't change that; what's built, and in what order, does.
  - **Voxel data further out than the meshes** (world/StreamOrder.h DATA_RINGS = 2): generated two rings past the
    meshed ones, and a load sorts before the meshes two rings in. Loads also jump the workers' queue. You stall only
    where the data isn't (physics reads it), and that's cheap to keep ahead.
  - **Your heading first:** moving, a column is ranked by its distance from your path over the next 2.5 s (half
    weight for how far along it is), so the workers build what you're driving into, not what's behind you. Standing
    still it's nearest-first as before. main.cpp hands WorldStreamer::setMotion the camera's smoothed velocity (a
    jump of more than 64 voxels in a frame is a teleport: reset).
  - **An ATV waits for its ground** (Simulation::atvGroundLoaded): where the ground under it or just ahead hasn't
    loaded, it's held (as a person on foot already waits), instead of reading the unloaded column as air.
  - atv_test drives the streaming at top speed with the measured costs: where the workers keep up nothing changes;
    where they fall behind (the island on 3 workers, or 7 at half speed) the time with nothing drawn just ahead drops
    from 27 s to 2 s and from 24 s to 5 s of a 36 s drive, and the data is never missing under the rider
    (`STREAM_SWEEP=1` prints more draw distances and speeds).

- The Vertical Slice world (2026-12-04, Claude; Eddie: "a test map to lay all our features out", built step by step
  from the browser mock-up: "slicing our world with vernoli noise", "a starter lake near one corner, a big lake in the
  opposite corner, and 3 other lakes", "roads between lakes ... wide as 3 atvs", "plains, then collapse towards our
  maple forest", "draw roads around the lakes", "fill everything on the border with mountain tiles, then a ring of
  maple", "lakes cannot be placed along the maple ring", "mystery lake ... one road to this lake, ring around it", "a
  portal in a plains tile", landmarks "by road, not by air", "a fishing shack", "a bonfire ... so they see it when they
  approach", "no cooking pot", "the hollow", "accessible from the starter island by portal", "no mob spawns yet").
  - **A new world type, Vertical Slice** (New World > Slice; `newworld <name> <seed> slice`; saved as `slice`), the
    large island's size (128 chunks). Planned by worldgen/SliceChart.h (a G x G chart, 32 voxels a sample: Voronoi
    sections; the mountain border and its maple ring placed first and never overwritten; six lakes; roads by A* with
    the valley's steepness cost, 36 voxels wide; a ring road round every lake; plains along roads and shores
    collapsing to maple; the Hollow round the mystery lake; the start, the portal, the fishing shack, five
    landmarks, a bonfire by each lake; lakes 1-3 and landmarks numbered by road distance). Built into columns by
    worldgen/SliceGenerator.h: rolling ground (±8 on the plains to ±16 in the maple), mountains rising to a wall,
    each lake its own level with a bed 12-16 deep and flush banks, roads levelled across and eased along, pads under
    every place. The places are built as you come near (GameSession::tickSlice, sky.dat `slice`): bonfires, the fish
    market as the fishing shack, stone pillars as placeholder landmarks. No cooking pot; no roaming spawns.
  - **New biomes** Maple forest and Hollow (island::MapleForest / Hollow, appended: no renumbering): maples, snags and
    birches, leaf litter, ferns and mushrooms in decorations.toml (`maple_forest`, `hollow`).
  - **From the starter island:** portals.toml `vertical_slice` (type slice, `seed = 7`: the same map every time, 4 h);
    `seed` is a new portals.toml field (world/Realm.h). Its gate home stands on a levelled pad in the plains by the
    starter lake (SliceGenerator::gateSite).
  - **New World preview:** the slice's chart from above with its places marked (MainMenuScreen drawSlicePreview).
  - **Each lake its own fish** (fish.toml `lakes`, game/Fishing.h Spot::lake from SliceGenerator::lakeKeyAt): in a
    lake with its own table only fish listing it bite (junk and chests still can). Twelve new fish, each with a
    roasted meal and an icon (tools/gen_roasted_fish.py now writes the roasted ones' description; tools/
    gen_item_icons.py): pumpkinseed (starter), largemouth bass (lake 1), bullhead and bowfin (lake 2), whitefish and
    lake trout (lake 3), walleye, muskellunge, sturgeon and Old Muskie (big), pale gar and the Lantern-Eye (mystery).
    The mystery lake's bottom holds far more chests. The journal counts a fish once however many lakes list it.
  - **tools/vertical_slice_map.html:** the browser map builder (the same rules, its own numbers): try a rule there
    first. valley_test checks the slice (its rules on eight seeds; roads drivable and level, the starter lake holding
    its water, the start dry, the portal's pad level, the trip in portals.toml; `SLICE_MAP="seed file.ppm [step]"`
    draws its land); fishing_test checks each lake's table.

- Items, menus and hands (2026-12-04, Claude; Eddie: "flesh out our items a bit and maybe do something with our menus",
  "swords should be usable out of combat as normal. Anything else in the right hand should be interacted with using
  right click or right trigger ... With nothing in the left hand, left click or trigger can simply work as an interact
  key", "the left handed item should have priority", "the fishing rod could have access to some of the sword light
  attacks with the right shoulder"; legacy soups "can become weak foods for now"; "keep e"; "blocks can remain the
  same").
  - **Descriptions** for all 128 items in items.toml (`description`; blocks and decorations get a line from code):
    what it's for and where it comes from (a fish says which waters it's caught in, read from fish.toml).
  - **Prices** for the 68 items that had none (tools, weapons, armour, spellbooks, seeds, crops, baked goods), so traders
    can deal in them; the fish market still refuses tools and spellbooks; dev tools stay unpriced.
  - **The item card** (ui/ItemCard.h, game/ItemInfo.h): on hover in the inventory and every list menu: the icon, name,
    what kind of thing it is and where it goes, the description, and the numbers for its kind: a meal's health, stamina,
    regen and how long; a snack's heal; a drink's restore; damage and weight; a shield's guard; a worn piece's slot;
    stack size; the sell price.
  - **Icons for everything**: any item with a held model is drawn from it (the drinks' cans too); fish, roasted fish,
    meals, bread, crops, seeds, flour, junk and coins are painted (tools/gen_item_icons.py → data/textures/
    item_icons.png + item_icons.toml, copied into the icon sheet at load). The letter squares only for what's left.
  - **One list layout** (ui/ItemList.h) for the Roast, Cook, Market, Trade and Bank menus: each row the item's icon,
    its name and a line or two, its buttons on the right; the list scrolls (the wheel; the pad off its ends) with a bar
    down its side instead of pages; hovering a row's name shows its card. Roasting keeps its own quick menu (the cheap
    way to food on the go, dungeons included); the cooking pot is apart from it.
  - **Weak meals:** bread, berry pie, baked potato, Vegetable Stew and Carrot Soup take a food slot now, weaker than a
    roasted sardine (10-14 health, 6-10 stamina, 7-9 min). Raw carrots, cabbage and berries stay quick-heal snacks.
  - **What's in hand, out of combat** (game/Hands.h, one table by item type):
    - right hand: RT / right click uses it (a spellbook casts, a grapple throws, a drink is drunk, a can thrown, food
      eaten, the MP3 player opens); a weapon swings: RT heavy, RB (the right shoulder) its light chain; with the mouse,
      left click swings while the left hand is empty;
    - left hand: LT / left click uses it (a shield or weapon guards, a spellbook casts, a drink is drunk …), first
      when both hands want the button;
    - nothing in the left hand: LT / left click interacts, as E does (E stays);
    - the hammer, dev tools, hoe, axe, digging tools, watering can and blast wand keep their own buttons, blocks and
      decorations keep left click to place and right click to break, and the fishing rod has its buttons while its
      line is out. Combat stance is as it was.
    - New action **Swing out of combat** (Controls; the pad's RB out of combat). The HUD's control hints show what each
      button does with what's in each hand. A shield in the left hand guards out of combat too.
  - **Swords out of combat stance:** a weapon in hand from the hotbar attacks as in combat, no need to draw with R.
  - **The fishing rod's swings** (movesets.toml `rod`: the sword's first two lights, the rod's damage 4) on RB; it
    isn't a weapon (no weapon slot).
  - Script command `mouse <x> <y>` (the pointer there: hover shots).
  - Tests: controls_test (every kind; the hands table: a sword alone, sword and shield, sword and spellbook, drinks in
    either hand, the MP3 player in either hand, can and food, the rod and its line out, the hammer over a shield, a
    block, a fish; RB is the swing; a sword swings out of stance; a drink in the left hand drunk), farm_test (the weak
    meals; a raw carrot still a snack).
- Cooking pot, meals and drinks (2026-12-03, Claude; Eddie: "add a cooking pot and make sure one spawns on the main
  island", "the most basic thing to create would probably be broth", "we should be able to drink one in combat to
  recover", "a 6 pack of all drinks should be equiped in the X slots", cans "throwable" and "picked back up").
  - **The cooking pot** (structures.toml `cooking_pot`: an iron pot on three legs over its own fire, so it stands
    anywhere; in the hammer's build menu): E opens the Cook menu (ui/CookScreen.h): each recipe with its meal's
    numbers, what it takes, how many you could make; cook one or all; what a recipe is short of. The Starter Island
    places one by the spawn bonfire (GameSession::tickStarter, `cooking_pot` in sky.dat: an island made before gets
    one too).
  - **Recipes** (data/registry/recipes.toml, game/Cooking.h): Broth from any fish, vegetable or seaweed; Simple Fish
    Stew (broth + 2 fish); Fish & Vegetable Stew (broth + fish + vegetable); Hearty Stew (beer + broth + 2 fish).
    "Any fish" is any item with `cook_as = "fish"` (every raw fish; carrots, potatoes and cabbages are vegetables,
    seaweed is seaweed), the cheapest carried going in first so a rare fish isn't stewed while a sardine will do. A
    drink cooked with gives its can back. No salt or other fetched gate.
  - **The meals** (items.toml, food slots like the roasted fish): Broth 24 health / 16 stamina / 1.5 regen / 13 min
    (beats 13 of the 22 roasted fish), Simple Fish Stew 34/22/2.0/18 min (health), Fish & Vegetable Stew 32/30/2.0/20
    min (balanced), Hearty Stew 50/32/3.0/25 min.
  - **Drinks** (game/Drinks.h): Beer (all stamina), Soda (half health), Energy Drink (half of each), six to a slot.
    Drunk with a short gulp (movesets.toml `drink`, the Drink clip): it takes effect as its active window opens; a
    hit before then stops it and the drink is kept. From a combat X / Y / B slot or quick option, or left click from
    the hotbar. Each leaves an **Empty Can** (stacks 24, sells back for a coin): thrown (`throw_can`, the
    OverhandThrow clip; X / Y / B or left click from the hotbar) it flies, knocks a little what it meets, and lands as
    a pickup (Simulation `throwCan`, Projectile `drop`). Held models from tools/gen_held_models.py (`can_*`).
  - **Where drinks come from:** the fishing trader sells all three; a `drinks` loot table now and then in bandits,
    bandit stashes, sunken chests and village houses. The Starter Island kit has a six-pack of each, put in both
    loadouts' X slots (CombatKit::makeDefaults: drinks in X, the spells then in Y; with no drinks, spells in X as
    before).
  - Tests: farm_test (the recipes, the cheapest fish first, broth from seaweed, the stews, the can back from hearty
    stew; the drinks' numbers, the six-packs in X; drinking in a fight, hit out of the gulp, the can thrown, landing
    and picked back up); sky_test (the starter kit).
- Grass: Short the default everywhere, tall plants up close, looking straight down (2026-12-03, Claude; Eddie: "the
  short grass setting looks better, should be the default, but the tall structures in the far render do not draw up
  close", "grass does not render looking straight down in third person").
  - Settings > Graphics: the Real-time light preset now sets Grass: Short too (Full stays a choice).
  - Placed grass drawn by the grass shader as tall as its sprite: the grass map keeps each placed plant's height (its
    stack of voxels: flags + 256 x height; GrassField `read`, `plantsAround`), a tuft's blades up to that tall
    (tallest in the middle), spread over about 3 voxels like the sprite (sprite_width 3), broader the taller;
    flower heads on their stems' height.
  - Third person looking down: the grass maps read their columns from the player's height (main.cpp `grassAt`), not
    the camera's (a camera high over the player was past the scan's 48 voxels below it: no grass round the player).
    The sprites' hiding near now counts the distance across the ground, as the grass shader does (not straight to a
    camera overhead). Seen from steeply above, blades lie over face up and the cards tip back (upright ones are
    edge-on from straight above).
  - Test: smooth_test "grass blades" (a placed plant's height from its stack; the presets).
- Plants up close to a chunk (2026-12-03, Claude; Eddie: "Very rough billboard popin", "maybe just 1 or .5 chunks
  then. It needs to extend further than it is now"). Placed grass and flowers drawn by the grass shader out to 128
  voxels at Full (a chunk; was 66), 64 at Short (half a chunk; was 48); the blades to 176 / 96 (were 115 / 80), the
  cards 352 / 192. Past the near map the mid map carries the plants: each of its cells (2 x 2 columns) keeps a placed
  plant on any of its columns (GrassField `plantsAround`), drawn there with that cell's blades (two flower heads, the
  tufts' taller blades). The mid and far maps 192 wide. Not yet tuned on a real GPU.
  - Eddie: "The terrain a few feet ahead looks completely different." Every blade now out to 32 voxels at Full, 24
    at Short (were 24 / 16), then fewer as the distance to the power 1.5 (was the square), at most 3 times as wide
    (was 4): the field ahead reads like the one underfoot. Placed grass near drawn as a tight clump round its voxel's
    middle (the far sprite's tuft), not spread across it; the far grass sprites a little lighter (a sprite is lit
    darker at its base than the blades).
- Plants painted further, grass back to 2.5 times (2026-12-03, Claude; Eddie, on a screenshot: "the billboards on the
  near plants are drawing way too close", "maybe 2.5x was better than 3.5x", "We also need new plant billboards that
  more closely match the shader plants").
  - Plants up close reach 66 voxels at Full, 48 at Short (were 42 / 30): the near grass map is 160 wide now (was 96),
    its blades in three rings (every blade out to 24 voxels, then as the density falls: OpenGLRenderer::drawGrass).
  - Blades to 115 voxels at Full, 80 at Short (were 160 / 112); the cards twice that, 230 / 160. The mid and far maps
    128 wide (were 176).
  - Past the plants' reach, the placed grass and flower sprites in the grass shader's look (chunk.frag `paintedPlant`,
    with Plants up close: Painted): the picture one of Kenney's clumps (the grass cards' pictures, texture unit 15)
    coloured root to tip like the blades, the painted ground's own colour at the root; a flower three round
    five-lobed heads with a warm middle in its colour over it. The flower colours now one table (paint.glsl
    `PAINT_FLOWER`) for the grass shader and the sprites; each flower sprite's tile carries its colour (paint class
    8 + colour, from the same names as the grass field's `plantCode`: buttercups, cornflowers and the rest now hide
    near too, not only poppies and daisies). Plants up close: Sprites: the old pictures everywhere.
- Grass much further (2026-12-03, Claude; Eddie: "the close grass blades probably need to be drawn 3x or 4x further.
  And the lower res panels probably need to go twice as far as that"). Blades now reach 160 voxels at Full (were 46),
  112 at Short (were 32); the grass cards 320 / 224 (were 140 / 96).
  - Blades in three rings (OpenGLRenderer::drawGrass): the near map as before (a cell a voxel, every blade, the plants
    up close) out to 44 voxels (Short 32), then a new mid map (`gGrassMid`, a cell every 2 voxels, 176 wide) in two
    rings to the reach. How many a voxel: all of them out to 24 voxels (Short 16), then fewer as the square of the
    distance, each wider by as much (the same cover on screen, at most 4 times as wide), never under 0.6 a voxel
    (Short 0.45), thinning out over the last fifth. Further off, less root-to-tip contrast (the wide blades would
    show their pale tips). Each ring's instances sized to its nearest cell's need: about 285k instances at Full, 87k
    at Short (was 101k at Full: Short is now cheaper than the old Full).
  - The cards' map a cell every 4 voxels, 176 wide (`gGrassFar`), 3 cards a cell, coming in across 0.7-0.95 of the
    blades' reach.
  - The big maps fill a budget of cells a frame (6000), the rows nearest the camera first (no hitch on loading a
    world), and the renderer sends only the rows read (`rowDirty`; all of it when a third or more changed).
  - Blades on a slope follow the smooth ground across single-voxel steps (they stood on each block's top: rows on a
    valley's hillside); a ledge of two or more still splits them.
  - Plants up close: 42 voxels at Full, 30 at Short (inside the near blades' square).
  - Test: smooth_test "grass blades" (the coarser maps' cells, the read budget nearest first).
- The far land painted (2026-12-03, Claude; the agreed plan: "far terrain colours from the palette"). With Settings >
  Ground look: Painted, the distant terrain (shaders/far.frag) uses the near ground's palette: its grasslands with the
  same light-and-shade masses, cool drifts and blue-green areas as the ground and blades near (so the two meet without
  a seam), a touch darker (the near grass reads darker under its blades); dirt, sand, snow in their palette colours;
  the steep faces warm grey rock in broad bands, as on the near ground; the shade cool (`paintShade`). The far land
  is built from each block's texture average with no material in it, so main.cpp hands the shader those averages that
  are a painted material's, with their class (render/FarTerrain.h `paintKeys`, made with the paint classes); a
  colour near a key is painted as that material, a mixed one (a biome's tint, a forest's edge) keeps as much of its own
  as it is off the key. Forests, water and lava as they were. Ground look: Textured: as before. No rebuild on
  switching (a uniform).
  - Grass cards: their feet nearer the ground's own colour, more spread in height, and their ground blended across
    the steps of a slope (on a valley's hillside they showed as rows).
- Grass cards past the blades (2026-12-03, Claude; the agreed plan after Eddie's "Any kenny assets for grass come in
  handy here or not really?"). **Settings > Graphics > Grass far: Off / Cards** (`[world] grass_far`, default Cards;
  in the presets: off for CPU (low); script command `grasscards 0|1`; only with Grass on).
  - A ring of grass clump cards from where the blades thin out (they thin in across 0.55-0.9 of the blades' reach) out
    to 140 voxels at Full, 96 at Short (thinning out over the last 30%); past it the painted ground carries on. Each
    card stands on the ground, turned to the camera about the up axis (a little each way), its top swaying with the
    same gusts as the blades; coloured root to tip from the same palette (the clump's own shading kept), lit the same
    way, so the two meet without a seam. None where placed grass stands; flowers' sprites show through.
  - The cards' map: a second, coarser GrassField (`gGrassFar`, a cell every 3 voxels, its middle column read, reading
    further up and down, one row re-read a frame); OpenGLRenderer `drawGrassCards` (one instanced draw, 2 cards a
    cell; the map on texture unit 13, the pictures on 15), shaders/grasscard.*.
  - The pictures: data/textures/grass_cards.png, 8 clumps made by tools/gen_grass_cards.py from Kenney's Foliage
    Sprites (CC0, art/foliage), several tufts side by side, the back ones darker and shorter.
  - Test: smooth_test "grass blades" (the coarse map's cells and their middle columns).
- Plants up close (2026-12-03, Claude; Eddie: "Does it make sense to have an option to redraw close grass and flowers
  with our shader? There's already flower voxels and we can do the dots with the shader?", and "Grass looks a bit too
  small and sparse"). **Settings > Graphics > Plants up close: Sprites / Painted** (`[world] plants_close`, default
  Painted; script command `plants 0|1`; only with Grass on).
  - Near the camera (46 voxels at Full, 32 at Short) the placed grass and flower sprites are hidden (chunk.frag, by the
    tile's paint class 6 grassy / 7 flower, faded out by alpha across the last fifth so they dissolve rather than pop)
    and the grass shader draws them instead: placed grass as every blade the column has, 1.6 times taller (2.4 for tall
    grass); a flower as three round, five-lobed petal blobs in its colour over the blades, facing the camera, swaying
    with them, a warm middle (shaders/grass.vert `FLOWER`, the order of main.cpp `plantCode`).
  - The field's map carries each column's plant (render/GrassField.h flags: 1 blades, 2 shade, 4 x kind; 1 short
    grass, 2 tall, 3 + colour a flower); blades now grow under placed plants (the plant kind decides how).
  - Bigger, fuller blades: 2.2 voxels tall at Full, 1.8 at Short (were 1.3 / 1.1), half again as wide, 12 / 7 a
    column, all kept out to half the reach (was a third).
  - Test: smooth_test "grass blades" (short grass, tall grass and a flower each give blades and their kind).
- The web nearer at a low look (2026-12-03, Claude; Eddie: "at this angle we don't need it drawn that far. Though
  from above, it should definitely be drawn that far. We should reduce the draw distance probably based on view
  angle"). chunk.frag: the web's fade (where a cell gets to a few pixels) comes 2.5 times nearer when the look across
  the water is under about 6 degrees, easing back to as far as before from 30 degrees up (looking along the water the
  cells crowd into thin stripes toward the far shore); past it, the same pale wash.
- Painted ground and two-tone grass (2026-12-03, Claude; Eddie: "Procedural painted is probably the right move", the
  palette picked against the toon water, "2 tones of grass blades for variation", "blue toned sections of grass in some
  area" (shader only to start), and his reference: grass as big masses of light and shade). **Settings > Graphics >
  Ground look: Textured / Painted** (`[world] ground_look`, default Painted; not in the presets: it costs no more).
  - The smooth ground painted by material instead of its block textures (shaders/paint.glsl, shared with the blades):
    grass, dirt and paths, sand, rock, snow, each blending slowly between its light and mid colour (large soft masses,
    a breath of fine variation, no texture); a slope shows the block's under material (a grass bank its earth), rock on
    the steepest; the shade leans toward the water's blue, the light stays warm (`paintShade`). A block's material from
    its name (main.cpp, each atlas tile a class: OpenGLRenderer `setGroundPaint`, uniform `uPaintClass`); anything else
    keeps its texture's average colour.
  - The palette (hex in paint.glsl): grass #8DB842 / #5E9A34, a cool tone #4E8C4A, blue-green #4F8F86; tips #C8D86A,
    #9CC27A, #A6CFC0; dirt #A87A4E / #8A5F3C; sand #E8D29A / #D4B879; rock #A49B8A / #7E776C; snow #F4F6F7 / #D6E2EA.
  - Blue-green areas: broad patches with soft edges from slow noise (not by height: worlds sit at different heights),
    the ground and the blades both.
  - Grass blades: the root is the painted ground's own colour there, the tip one of two tones (warm or cool, the cool
    more likely in the cool drifts), pale teal in the blue areas; thicker and a little taller on the sunny swells of
    the ground's masses, thinner in the troughs (the reference's light tops and dark bases). Ground look: Textured
    keeps the blades' old colours. Script command `groundlook 0|1`.
  - Not yet: placed grass and flowers redrawn by the shader near the camera (next), the far terrain's colours from the
    palette, clump cards for the middle distance (the Kenney grass shapes).
- The water's web unbroken, kept further out, and the far water's colour (2026-12-03, Claude; Eddie: "far drawn chunk
  water color does not match. Also specular effects are very visible from far away, but the vernoli fades at a very
  close distance. There are also a lot of breaks in the vernoli effect").
  - **Unbroken lines** (shaders/waves.glsl `wvBlobs`): the web is now the true distance to each cell's border (the
    points nearest it), a smooth minimum over its borders with all its neighbours, so every line runs on at one width
    and the cells' corners come out rounded with small pools where lines meet. Before, each cell's own blob of circles
    was cut against an approximate half-way line: lines thinned, blurred and broke off, and big patches of foam
    showed where the circles fell short. Its edge is antialiased by its own slope (a pixel wide, crisp near).
  - **Kept further out** (chunk.frag): drawn until a cell is a few pixels across (it faded where it was some 15), its
    lines widened to most of a pixel on the way so they thin out evenly, then the pale wash they average to.
  - **No sparkle far off**: the fine ripples and the glints off them fade out where they get smaller than a pixel
    or two (they only sparkled there); the sun's broad highlight stays.
  - **The far water** (render/FarTerrain.h, shaders/far.*): water's top in the distant terrain is marked (alpha 64)
    and, with Water: Waves and Water look: Toon, drawn as the near toon water comes to at a distance (its deep blue,
    a little sky by Fresnel, the web's wash) instead of the water texture's average (a light blue). Plain keeps the
    old colour.
  - **On a running river** the two copies of the web carried by the flow (the step fix) are each cut crisp and then
    crossfaded, now over 8 seconds; mixing their distances before the cut left only the bits where both copies'
    lines met (the web in pieces).
  - Merged with the other agent's grass blades (VoxelRPG_grass.zip, against 57102e7).
- Kept ground, flush banks and waterfalls (2026-12-03, Claude; Eddie: "We may need a much cheaper way to calculate
  ground height going forward. Maybe the ATVs and other objects would also want that code?", "Go ahead and do 1 and 2",
  and "Multiple NPCs still drag on this current build. That ground cache is essential").
  - **The ground, kept** (world/GroundCache.h): feet (the player's and every NPC's) and ragdolls asked
    smooth::groundHeight, which reads some 1,200 voxels, again and again for the same few columns. Now each column's
    skin quad is kept (per height band) and only worked out again when the chunks it read may have changed:
    ChunkManager keeps a stamp per chunk (`groundStampAt`, moved on by `markMeshDirty` and `setChunk`). The same
    answers bit for bit; in the test an ask kept costs under a microsecond (29 without). One cache for all the feet,
    one per ragdoll (small). smooth::groundHeight is split into `groundQuads` / `pickGround` so the cache shares its
    math. Next to plug in: the ATV's wheels (sim/Atv.h `groundAt`).
  - **Where a crowd's time goes:** `dbg` now prints the people posed last frame, the time posing them, the feet's
    share of it, the simulation's time since the last `dbg`, and the cache's kept / worked-out counts. Here (no GPU,
    20 people on seed 42's river): posing about 1 ms a frame, the feet most of it; the simulation of 16 people about
    0.3 ms a tick headless.
  - **Banks flush with the water** (worldgen/ValleyGenerator.h): a pond's, the lake's and a river's lip stood a voxel
    over the water's top, a brown strip of bank all round. Now they're at the water's top (a river's with a quarter
    voxel's slack, where the level read beside the water is a hair under it). Only in valleys made from now on
    (world.vxrp `banks=flush`, WorldSaveManager `getFlushBanks`); an older valley keeps its banks a voxel over, so its
    new chunks meet its saved ones. valley_test's water sweep passes on 103 seeds.
  - **Waterfalls** (Settings > Graphics > **Waterfalls: Plain / Falling**, with Water look: Toon): a fall's face is
    the toon blue with white streaks running down it (chunk.frag, the water-side branch: stretched value noise, two
    layers); spray where it lands (`fall_spray` in particles.toml), from each fall's foot the mesher finds (Mesher
    `findFalls`: water over a drop of 2 or more, every other voxel along the lip; a one-level step isn't one: its
    slope covers it). More spray for a longer drop; only within 70 voxels; off with Particles off. Script
    `waterfalls 0|1`.
  - **No streaks where a river steps down** (chunk.frag, Water look: Toon): the web was carried by the river's flow
    from the start of the game, so where the flow changed (a step down a level, a bend) it was pulled out further and
    further into thin stripes along the step. Now two copies of it are carried, each for 5 seconds and then started
    again, half a period apart and crossfaded. Still water draws one copy, as before. Toon (blots) and Plain are as they were.
  - Tests: smooth_test (the cache's answers the same as groundHeight's, kept when asked again, thrown out when dug
    under; a fall's feet found, none on a one-level step); valley_test (new banks meet the water, old ones stand a voxel
    over; `VALLEY_WATER_SEEDS="..."` runs just those seeds).
- Grass blades (2026-12-03, Claude; Eddie: "Can you implement the grass shaders as discussed?", after the anime grass
  tutorial: "With lod so we don't draw everything", "the grass blades shouldn't be drawn under our placed grass").
  **Settings > Graphics > Grass: Off / Short / Full** (`[world] grass`; the presets: CPU (low) Off, Recommended Short,
  Real-time light Full). Thin blades over grass blocks round the camera, made on the graphics card each frame from a
  small map of the ground (render/GrassField.h: per voxel column round the eye, the grass block's top and whether
  blades grow there; it follows the eye a column at a time and re-reads 3 rows a frame, so edits show within a second;
  nothing kept in the chunk meshes). One draw (OpenGLRenderer `drawGrass`, an instance a blade, shaders/grass.*):
  Short 32 voxels round at 4 a voxel, Full 46 round at 8, all of them in the near third, thinning to none at the reach
  (the ground's colour carries on); none under placed grass (blocks named *grass*: tall grass, tufts) nor on paths or
  under water, but round flowers as anywhere; darker and stiller under leaves. Each blade tapers, leans its own way and
  bends with the wind as an arc (its length kept; gusts rolling downwind, its own flutter); lit as one soft mass
  (normals from a slow noise over the field, wrap-around light, the sun's and hills' shadows), two greens mixed by
  noise, the root dark and the tip lighter toward yellow, darker where bent over; no shadows cast. Script commands
  `grass 0|1|2` and `graphics 0|1|2`. Test: smooth_test "grass blades" (the presets; grass, a placed plant, leaves,
  water, a path; stepping a voxel reads only the columns coming in).
- The water's web and shore (2026-12-03, Claude; Eddie: "the shoreline still looks off ... I wanted the surface to have
  some voronoi ripples like windwaker", then his reference, the Wind Waker ocean shader, and "do the water").
  **Settings > Graphics > Water look: Plain / Toon / Toon (blots)** (with Water: Waves); Toon is the new look, Toon
  (blots) the one before it.
  - **The web** (shaders/waves.glsl `wvBlobs`): the reference's foam is the thin gaps between packed circles; ours is
    made our own way (no code or circle layout of the reference): a jittered grid of points drifting in small circles,
    each point's blob three overlapping circles round it, cut back half way to the next point and rounded where the
    circles meet the cut, the whole warped a little so the cuts bend. A blob is about 7 voxels across; the gaps a
    little wider on a running river and right by the land; a second, finer layer of blobs a second blue under it; past
    where a blob is a few pixels it fades to the colour it averages to (no shimmer). Less sky in it than before: flat
    colour first.
  - **The shore by its distance from the land**, the same from any camera: the mesher works out each wave corner's
    distance to the nearest land column (half voxels, 0 to 3.5: Mesher `shoreDistances`, pad0 bit 6 and pad1 bits 6-7;
    read up to 8 voxels into the sections round, so both sides of a seam agree), and the shader draws a solid white
    edge that breathes with the swash and broken rings rolling in to it. The depth behind the water now only draws a
    hair-thin line where it meets something standing in it (a post, a lily pad, a leg). Before, the whole shoreline
    came from that depth, so its width changed with the camera's angle and it followed the voxel steps of the bed.
  - Left for the terrain: the brown strip of bank where a valley's bank stands above the water (done: "Kept ground, flush banks and waterfalls").
  - Tests: smooth_test (each corner's distance to the land; the same on both sides of a seam). Script `waterlook 0|1|2`.
- Crowds, loading and the Settings page (2026-12-03, Claude; Eddie on his low-end PC with no graphics card, on
  Recommended: "running much better now", but "multiple npcs running around really drags frames regardless of
  machine", "chunks load in very slowly", and "a lot of settings were hidden" by the presets).
  - **Feet on the drawn ground:** each foot's ask of the smooth ground (smooth::groundHeight reads some 1,200 voxels
    round it, each up to three times) is kept while the foot is still: asked again when it has moved 0.2 voxel or
    0.15 s has passed (CharacterAnimator `footAsked`; a body standing about asks ~12 times a second for both feet
    instead of 120). The voxels read are remembered for the frame (world/VoxelMemo.h: both feet and nearby bodies
    read nearly the same box; each voxel read once, not three times); the ragdolls' ground the same per ask.
  - **Loading:** the erosion filter was two thirds of making a valley chunk (59 of 78 ms here); its noise skips the
    cells too far away to weigh anything before the exp, cos and sin (the same sum: checked bit for bit on 2 million
    random inputs against the old code), so a chunk takes 41 ms. Worlds already made don't change.
  - **Settings:** the effects and speed rows are back on the Graphics page, under the preset (one page that scrolls,
    with a bar down the side); every setting is there to change, the preset just sets them at once, and changing one
    makes it Custom. Tabs: General, Graphics, Sound.
  - Tests: anim_test (standing still, the feet ask the ground a few times a second); valley_test `VALLEY_BENCH=seed`
    times a chunk's generation.
- Graphics presets: baked light first (2026-12-02, Claude; Eddie: "I want this to be baked lighting first so the ray
  traced real time shadows isn't exactly high settings, it's another experience from the default", and the third
  one's name: "Real-time light"). **Settings > Graphics > Graphics: CPU (low) / Recommended / Real-time light / Custom**
  (`[world] graphics`; game/Settings.h `applyGraphics`, `matchesGraphics`, the rows each sets in `forGraphics`).
  - **Recommended** (the default): the baked light (block and sky light, the canopy's shade, the hills' shadows) with
    every other effect on (leaf cards, waves and the toon water, glow, occlusion, the speed rows); **no real-time
    shadows**. **Real-time light**: the sun's shadow maps (High), every frame, every leaf block casting, all the cards
    full, fine crown blobs, cloud shadows. **CPU (low)**: for weak graphics: no shadow maps, Leaves: Soft (no cards),
    Water: Moving, plain water look, no glow or occlusion, the far trees' blobs, card reach 150, fewer particles, the
    sky world's far islands as tops only. The distances and the render scale stay the player's.
  - Changing any row a preset sets makes it **Custom**; choosing a preset again puts its rows back. A settings file
    from before presets loads as Custom (its rows as they were); Reset to defaults is Recommended. The repo's
    data/settings.toml is on Recommended (Shadows Off).
  - The Settings screen: the tabs in their own row under the title, the panel 700 wide, and a page taller than the
    window scrolls (the wheel, or the pad off a list's end). Script `settings <page> [scroll]` opens it on a tab.
  - Test: smooth_test "graphics presets".
- Speed, first pass (2026-12-02, Claude; Eddie's laptop at 5 fps in a dense valley forest with everything on: shadows
  100-119 ms, world 50 ms, 21-24 million vertices; the tree agent's prompt for what to try, in its order). Every change
  has a row in **Settings > Graphics** back to the old way (script `speed 0|1` flips them all for comparing).
  - **Measuring (F3):** two new lines: what was drawn last frame by kind (cubes, other leaves, leaf cubes under cards,
    cards, crowns, smooth ground, water: thousands of vertices, indices for the indexed ones), and each shadow map's
    (vertices, sections, "kept" when not redrawn) with the frame's GL draw calls; the GPU timers now split "shadow
    near" and "shadow far". The script's `dbg` prints the same (OpenGLRenderer `DrawStats`).
  - **Far shadows: Every few** (`shadow_far`): the far map is redrawn every 4th frame, or sooner when the camera has
    moved 12 voxels or the sun a little; in between it's read with the matrix it was drawn with (Shadows.h `farValid`).
  - **Shadow trees: Blobs** (`shadow_trees`): within the cards' reach the crowns' blobs cast for the leaf cubes under
    cards (solid: no cut-out test), plants are left out of both maps (they cast none: the shader threw them away), the
    far map has no cards; the solid cubes cast through a depth-only program (shaders/shadow.frag: no discard in it, so
    the GPU can reject hidden pixels before running it); a map is drawn in parts (solid, smooth ground, crowns, leaves,
    cards), each part over every section, so each program is set once a part instead of switched per section. The
    sections are gathered once for both maps and culled against each map's box.
  - **Leaf cubes near: Skipped** (`near_leaf_cubes`): the leaf cubes under cards are their own range at the end of the
    cut-outs (Mesher `cardLeafCount`; the plants a range before them, `plantCount`), so within the cards' reach they
    aren't drawn at all (chunk.frag threw their pixels away anyway: the same look).
  - **Card density: Fewer far** (`card_density`): each group's cards are in a shuffled order (LeafCards.h), so drawing
    the first part of each group is an even thinning: all of them within 48 voxels, down to a third at the reach.
  - **Card reach** (`card_reach`): 150, 220 or 300 voxels (300 as before).
  - **Crown blobs: Coarse** (`crown_detail`): the blob's skin on every other voxel (CrownMesher `build(..., step)`): a
    quarter of the triangles, the same rounded shape; it reads a voxel further into the sections round (HALO 4, and
    ChunkManager's REACH for edits 4).
  - **Far trees: Blobs** (`far_trees`, off by default: it changes the far look): past the cards' reach a section's leaf
    cubes under cards are left out and the blob drawn instead (solid and cheaper; a crown thinner than 3 voxels has
    none, so thin trees thin out far off).
  - **Draw order: By kind** (`draw_order`): the world pass draws each kind of mesh for every section before the next
    (the cubes, the smooth ground, the crowns, the cards, then the cut-outs: OpenGLRenderer `drawWorldByKind`), so each
    program is set once a kind instead of switched four or five times a section; near to far within each, the cubes of
    every section first (everything after is depth-tested against them). The same picture (compared in shots).
  - The crowns' blobs take 16-bit indices when they can (half the index memory and reading).
  - **CPU:** the world's programs look their uniforms up once (render/UniformCache.h `uniformLoc`, used by
    OpenGLRenderer, TerrainLight and Shadows: some 60 lookups a program a frame, and again for each shadow map).
  - Tests: smooth_test (the cut-out ranges: the leaf cubes under cards last and all of them; half the cards still round
    the whole crown; the coarse blob: under half the triangles, closed, closed across a section's edge). 47 tests pass.
- The crowns' soft middles (2026-12-02, Claude; Eddie: "I'm still a bit upset by the inner leaf voxels showing too
  prominently up close ... Just put a green gradient behind our billboards instead?", "we should cull based on our
  soft blob"). With Leaves: Cards, the leaf cubes under the cards are no longer drawn near (still past the cards'
  reach, and in the sun's maps); in their place each crown gets one rounded blob (render/CrownMesher.h: a surface-nets
  skin over the leaf voxels, a 5 x 5 x 5 count, cut at 80 of 125 so it sits about a voxel inside the leaves and never
  pokes past the cards; a crown two voxels thin has none, only cards), shaded as a soft gradient (shaders/crown.*:
  the leaf block's colour, lighter at the crown's top and toward the sun, darker under and inside; no texture, no
  edges). Drawn before the cards, so the cards on crowns' far sides, trunks and the ground behind are thrown away
  before they're shaded, and the occlusion queries see the crowns. The cards now come in groups by which way they
  face out of their crowns (LeafCards.h `groupOf`); a camera wholly on one side of a section skips the groups facing
  away (behind their blobs), and the sun's map draws only the sun-facing ones. Reads 3 voxels into the sections
  round (WorldStreamer now passes them for leaf cards too). tests/smooth_test: the blob inside the leaves, facing
  out, none for a thin crown, the card groups, a crown across a section's edge closed (0 open edges).
- Fix: a crash on quitting (Eddie's crash report 2026-12-02: AudioEngine::mix reading address 0x4 on the sound
  thread). The engine's globals were freed bank first, engine after, so for a moment the sound thread mixed
  recordings already freed. main now stops the sound device before quitting, the globals are declared the other
  way round, and the mixer skips a recording shorter than 2 samples (a looping one wrapped by size - 1).
- Toon water, second look (2026-12-02, Claude; Eddie: "I'm not super happy with the look of the water", with the
  Wind Waker ocean shader and a raymarched-noise water as references: "Use as inspiration"; our own code). The
  water's own pattern: two layers of round blots on a grid (waves.glsl `wvBlots`: two hashed circles a cell),
  drifting apart and wobbling sideways, shifted with the waves' height as seen at an angle, the first a second blue,
  the second the foam (more on rivers, by the shore, on crests); a clear bright blue; fine ripples from a sum of
  noise octaves for the glints (`wvRipple`); bright sky in the reflection wins over the water's colour. Replaces the
  squiggle foam from the first toon pass.
- Toon water, and lighter trees (2026-12-02, Claude; Eddie: "Finish up the water and apply the other shader layers",
  after two Shadertoys (ideas only: their code is CC BY-NC-SA), and on trees: "all the voxels should just be a single
  color", "the ones with normals pointing to the camera should be faded out", "LOD for far trees").
  - **Settings > Water look: Plain / Toon** (`[world] water_look`, default Toon; with Water: Waves). Toon: foam out on
    the water as hard-edged squiggles (warped noise cut sharp, two layers drifting apart, only on the crests: the
    troughs push it under; sparse on a still pond, more on a running river and near the shore); a crisp white line
    where the water meets anything (the scene's depth behind the water: OpenGLRenderer `copySceneDepth` before the
    water pass), broken up and breathing, a thinner line further out; the swash (the overlap's outer edge rising and
    falling, so the water runs up the beach and back: waves.glsl `swashAt`); the painted sky reflected (render/Sky.h
    `gSkyRefl`); the sun's highlight cut to a few bright flecks; a soft edge where the water meets the ground. Texture
    units 10 (the depth copy), 11-13 (the skies).
  - **Leaf cards**: one seen flat on or edge on thins away (its leaf shapes shrink), so the crown is made of cards at
    an angle; the crown's core is one flat colour on every side (no face shading); cards only within 300 voxels
    (`CARD_RANGE`; thinning out toward it), past that the leaf blocks are the trees; cards cast only in the near
    shadow map.
- The water's shape at the shore and between levels (2026-12-02, Claude; Eddie: "water needs to slightly overlap over
  neighboring blocks so we can have little waves on shore", "if height was slightly moved down relative to other
  blocks like minecraft ... the wave surface noise should be able to allow it to rise up with the waves"). Settings >
  Water: Waves only (Plain and Moving unchanged):
  - **Resting lower**: the top sits 0.12 voxel under its block's top and the waves rise and fall round that (crests
    can come over the block line), not held under the rim.
  - **Levels meet in slopes**: each corner's height is the average top of the water columns round it, so where a river
    steps down a level the two tops meet halfway (rapids) and the step's wall of water is gone. Where the shore is a
    level lower than the water (the generator's floating edges), the edge slopes down to it instead of standing as a
    dark wall (the "dark ticks along some shores").
  - **The shore's overlap**: the top reaches a voxel onto the land round it (emitShore; also from the land's own
    section when the water is all in the next one), fading out at its outer edge; the ground on the water's edge isn't
    held in the smooth skin any more (SmoothMesher `onShore`), so the skin slopes under the water there. The feet query
    takes water too (`groundHeight` `waterAt`).
  - **No cracks**: near a shore or a step the cells are 1 voxel (from the whole 2 x 2 block, so sections agree), and
    every corner's wave height is blended from the 2-voxel grid's corners round it.
  - Mesher.h `waterLevel` / `waterCorner` (pad1: the corner's level in twelfths, bit 0 over land), shaders/chunk.vert
    (`WATER_REST`, the blend), chunk.frag (the fade). tests/smooth_test: the overlap, the river step (both tops meet
    at 39.5, no wall), the lower shore (no wall, its corners come down), the shore's skin dipping (mesh and query).
  - Still voxel-stepped: the shoreline's outline (the overlap's fade follows the voxels); the foam line from the scene's
    depth (next) softens it. Script command `water 0|1|2`. Note: data/settings.toml (Eddie's) has `water = 1`
    (Moving): Waves is 2.
- Canyon country's gorges and floor; square bridges (2026-12-02, Claude; Eddie: "let's do it", after the style per valley).
  - **Gorges**: in canyon country the river runs in a gorge for two or three long stretches through the middle of the valley (`canyonGorgeAt`: none near the lake, the basin or a waterfall). The land beside it stands up as bedded rock walls 9 to 14 voxels over the water, flat-topped about 40 voxels back, then easing down to the land round about over another 55. It's a lift on dry ground only, after every cut, so the water is untouched; streams joining there run in slots through it. Trails and site pads keep their grading, so a trail reaches its ford or bridge through a notch. Measured from the river itself (`WaterHit::rd` etc.), whichever water is nearest, so a stream mouth doesn't break the walls.
  - **A rockier floor**: in the meadows and scrub, bedrock outcrops (limestone, red sandstone low down), red sand patches low in the valley, dirt and gravel; grass stays by the water.
  - **Square bridges**: a bridge now runs along x or z, whichever is nearer straight across the river where the trail crosses, from bank to bank and two voxels onto each, and the trail's points in the water move onto the deck. A diagonal deck came out ragged, its edges stepping a voxel at a time. Where neither way fits within the 90-voxel span it goes as the trail went, as before. A second trail crossing within 30 voxels of a bridge takes that one instead of building another beside it.
  - Tests (valley_test): canyon country's river is in a gorge for some of its length (32% on seed 7919), none by the lake or the basin, none in the Northeast; still no trail wading the river on seed 42. The water sweep is clean on 103 seeds.
- A style per valley: the Northeast, or canyon country (2026-12-02, Claude; HANDOFF's valley rebuild: "Northeast granite and mixed woods vs Montana limestone canyons").
  - **Two styles** (worldgen/ValleyChart.h `Style`, `applyStyle`, `styleForSeed`): a new valley gets one by its seed, about half each, and keeps it in world.vxrp (`valley=northeast|canyon`; WorldSaveManager `getValleyStyle`, passed to `makeGenerator`; server clients read it from the world file they're sent). A valley from before styles has no line and stays the Northeast, exactly as it was made. The New World preview says which ("Canyon country" / "Northeast woods").
  - **The Northeast** is the valley as it was: worn granite, moss and lichen, mixed woods.
  - **Canyon country**: six benches up the valley instead of four, flat with steep risers; the mountains and steep ground stepped into beds 12 voxels apart, tilted a little (`ValleyGenerator::terraceAt`; none by the water, like the erosion, so the chart still owns the water); the walls bedded rock (the existing strata: red sandstone beds low down, limestone above), bare where a riser is steep; drier open ground (dirt and gravel patches in the meadows and scrub, canyon-mesa bushes and rocks); half the trees, mostly pine. The high lake stays in its hollow there (flooded lowest first, on a flat bench it ran a long way down and ate the river).
  - Fix on the way: a stream holding a bench's level right up beside the river stood two voxels over it; a stream point whose own water touches the river's now stands at the river's level (`settleStream`).
  - Tests (valley_test): about half the seeds canyon; the Northeast has no beds; canyon country bedded, its walls showing them, its mountains stepped (6700 flat columns of 32000 against the Northeast's 1100, seed 7919), about half the trees; the whole-map water check runs each seed in its own style (clean on 103 seeds, half of them canyons). `VALLEY_STYLE=northeast|canyon` forces one for `VALLEY_MAP` and the rest.
- The River Valley's places: plunge pools, bridges, the lookout (2026-12-02, Claude; ROADMAP "waterfalls as places: a pool at the foot, a ledge path up the side", "landmarks: a ruined bridge ... a fishing lodge at the lake"; Eddie: "keep going with next steps").
  - **Plunge pools** (worldgen/ValleyGenerator.h "Waterfalls as places"): below a step of 4 voxels or more, a round pool at the lower water's level, wider than the water there and deeper in the middle (up to 9), its bed rock and gravel, rock round its rim; only where it fits (no water at another level within reach of its rim: on a cascade's ledges they'd overlap, so it's the bigger, lonely falls that get one; about 1.6 a valley). Its rim is the water's edge for the banks round it. A trail passing a fall of 6 or more runs on rock there (the ledge path).
  - **Bridges** where trails cross the river (`planBridges`): each run of the river's water along a trail is spanned by a plank footbridge 4 wide, its deck two voxels over the water (or at the lower bank), rails and posts along its edges, log supports down to the bed; the trail graded up to its deck at each end; stamped with its chunks like the sites. Streams stay fords. Seed 42: five.
  - **The lookout** (structures.toml `lake_lookout`, `Site::Lookout`): a timber deck by the high lake, a bench facing the water, torches on its corner posts, where the main trail ends: the spot at the top (the fishing lodge's place later). It's the last site in the list, so older saves' placed sites keep their numbers.
  - Tests (valley_test): every bridge's deck in its chunk over the water; no trail wades the river; the lookout by the lake at the trail's end; plunge pools counted in the water sweep (still clean on 103 seeds). `VALLEY_PLAN=1 VALLEY_PROBE="seed 0 0"` lists the pools and bridges.
- The River Valley reshaped: a winding river, a basin lake, ponds (2026-12-02, Claude; Eddie: "the river path looks pretty angular and consistently wide", "a few other meandering rivers and water sources. No more than 4. Just give us some more lakes and ponds", "the final outlet ... something besides a big cliff. Maybe a basin lake. Having it all walled off is good").
  - **The river winds**: traced with 16 directions on the full chart (it was the half grid with 8, rounded twice: straight runs and 45 degree bends), smoothed (worldgen/ValleyChart.h `smoothPath`: the trace's grid kinks, on a river wider than them, made columns flip between stretches), then meandering (`meander`: wide loops on the flat floor, tight in gorges, none at either end) and its width varying along it (pools and narrows). The streams wind a little too.
  - **The valley is closed**: no gap in the rim; the river runs down from the high lake into a **basin lake** in the south (the first of the chart's ponds: its own level; the river ends at it, at its level). You start on the river a little way up from the basin (`ValleyGenerator::startIndex`; the gate home beside it). The basin keeps 40 samples (about 480 voxels) from the high lake, so the climb between them is real.
  - **More water**: a fourth stream (streams may end in the basin too), and up to three **ponds and small lakes** in hollows of the floor (`addPonds`, `floodPond`), each with its own level, kept clear of the rest (still water: nothing runs in or out). The New World preview draws the basin and ponds.
  - Fixes on the way: the river's water near its edge is the nearest stretch of the same line (by distance past its edge, a wider stretch further along could win as the width varies, and the level jumped); a river or stream no longer reshapes a pond's water; a stream's raised bank falls away as steeply as the land (on a mountainside it filled the slope with a ramp out to its reach); the river's bank cut steepens smoothly before its reach ends (a seam); the banks use the chart's slope averaged (it stepped at every sample, and showed); a site's tier is where on the river it was put (with meanders the next loop over can be nearer); the basin search stays on the map.
  - Tests: valley_test (the river from the lake into the basin, south of it; every water column, planned, still clean on 103 seeds).
- The River Valley's land: the erosion filter, and sites and trails planned in the land (2026-12-02, Claude; Eddie: "no wide as an ocean, shallow as a puddle land", "a planning layer for sites ... a toggle; destroyed stays destroyed; never half a site"; steps 2 and 4 of the valley rebuild in HANDOFF.md, scaled to our finite worlds: "we are not making a game of the same scope").
  - **The erosion filter** (worldgen/ErosionFilter.h, MPL 2.0 in its own file: a port of Rune Skovbo Johansen's "Advanced Terrain Erosion Filter", by way of the bevy_erosion_filter crate, which keeps his defaults). Per column, no simulation: gullies and ridges down every slope, branching, at 90 voxels down to 6: exactly the scale the chart (12 voxels a sample) and the fine noise left empty. ValleyGenerator::erosionAt fades it by what the chart knows, not plain height (the author's own weak spot): ridges up high, a crease along every river, stream and the lake's shore so gullies run down to the water; gentle on the floor, full on the mountains, none at the water's edge; its level shift taken off (the valley keeps its heights). The chart still owns the water: the water's cuts and lifts come after the filter, and the whole-map water check still passes on 103 seeds. `ValleyGenerator::erosionOn` turns it off for comparing. A chunk takes about 49 ms to make instead of 25.
  - **Stream banks rise at least as steeply as the land** (the cut used a fixed gentle slope, so on a mountainside every stream sat in a cone cut out of the mountain a hundred voxels round): gentle banks on the floor, a V-shaped ravine on a mountain.
  - **Planned sites and trails** (ValleyGenerator::plan, world/ValleyPlan.h): with the world's `plan=on` (world.vxrp; on for a valley made from now on, portals.toml `plan` for a trip; an old save has no line and stays as it was), each site's pad is levelled, its voxels are stamped into its chunks as they're made (`carveSection`, `partsTop`), no tree or bush stands on it or on a trail, and trails run from where you arrive up past each bonfire to the lake's shore, with spurs out to the camps, dens and graves: A* over the chart, each step costing its length times 1 + (steepness x 6) squared, 16 directions (runevision's natural paths), the river and streams forded, graded into the ground (banks a voxel a voxel), packed dirt and gravel. GameSession::tickValley then only adopts a planned site (`StructureManager::adopt`: its record and spawner, writing nothing) if it still stands; one broken up before you came is left as it is. Saved chunks are never made again (destroyed stays destroyed), and every chunk of a planned world comes from the same plan (never half a site); unplanned worlds keep the runtime placing as before. Server clients plan alike (they make unmodified chunks from the seed). Console `valleyplan [on|off]` (a dev switch: from the next time the world is opened).
  - Tests (valley_test): the port against the original's own checks; planned vs unplanned land the same away from the plan; every site's voxels in its chunks when planned, none when not; the trail from the spawn past all four bonfires to the lake, walkable (7 of 1266 steps steeper than 3 in 4, seed 42), packed dirt underfoot; no tree on a pad; adopt takes a standing site and refuses a broken one without putting anything back; a new valley planned, an old save not (even read by a manager that just made a planned one); no water wall where trails ford. The whole-map water check now runs planned valleys, and only walks columns near water (0.7 s a seed). `VALLEY_MAP="seed file.ppm"` draws the valley from above (shaded relief, water blue, `VALLEY_PLAN=1` for the trails).
- The River Valley's water, one owner (2026-12-01, Claude; Eddie: "one owner for water", step 3 of the valley rebuild in HANDOFF.md). The tabled water bug is gone: seed 42 had its lake at 257 and its river leaving at 243, every stream joining 5 to 14 voxels off the water it ran into, 221 water columns beside lower dry ground and 129 stray steps in the water; now none, over 103 seeds.
  - **Every level is settled once, in the chart, from the lake down** (worldgen/ValleyChart.h "The water: one owner": `lakeShore`, `settleLine`, `settleStream`, `finishWater`). The land round the lake rises gently to hold it; the river leaves at exactly the lake's level and never rises; no water stands more than 4 voxels over the land under it (the banks are built up that much, a low levee, never a dam); streams end at the level of the water they run into, at that water's level where they touch it.
  - **Water slopes 0.2 voxels per voxel at most; anything steeper is a step** (`Line::step`): a riffle, a cascade's ledge on a mountain stream, a waterfall. Steps of 2 voxels or more get a rock lip. Through a bend tighter than the river is wide, at a hairpin, and either side of where a stream joins, the level holds (on the inside of a tight bend, columns side by side belong to stretches far apart along the river).
  - **Streams are checked as they're traced**: one that would pass the lake below the lake's level is traced again keeping off its shore, or dropped; streams keep off each other (they crossed at different levels). The river decides inside its own water.
  - **In the columns** (worldgen/ValleyGenerator.h): one rule for every water top (`waterTop`; the lake and river rounded differently before); every cut first, then every lift that holds water in, on dry ground only (a stream's bank was cut down into the lake's shore); `nearStep`.
  - Test: valley_test "every water column": every column of three whole maps (1.5 s each) for water beside lower dry ground and steps in the water but at the chart's steps; the river leaving the lake at its level; every stream meeting its water at that water's level. `VALLEY_SWEEP=n` checks n more seeds; `VALLEY_PROBE="seed x z"` prints the water near a column (`"seed 0 0"`: the joins and the big steps).
  - New valleys generate differently from before (the streams are picked again): a valley saved from an older build keeps its saved chunks, and new ones beside them may not meet.
- Plants lit by the slope they grow on (2026-12-02, Claude; Eddie: "Plants and such should have altered normals to be
  tangent to the now smoothed terrain"). **Settings > Plants on slopes: Upright light / Slope light** (`[world]
  plant_slope`, default Slope light). With the smooth ground, each plant takes the skin's own normal under it (where
  it's meshed: SmoothMesher `skinNormal`, the same quad its lift comes from), so a tuft on a hillside shades like the
  hillside (and its rounded-clump normals tip with it), instead of the coarse height map's normal or straight up. Packed
  in 5 bits on the plant's first corner (`smooth::groundCode` / `groundDir`: up and 31 directions on four rings; the
  same table in shaders/chunk.vert), which every triangle of the plant now ends on, so GL's flat values come from it.
  The light texture is still read from the air cell over the root. tests/smooth_test "plants on the skin": within 4
  degrees of the skin's slope, the triangle order, the directions round-tripping. Script command `plantslope 0|1`.
- Sun shadows (2026-12-02, Claude; Eddie: "Okay keep going"). ROADMAP "Rendering: the look" step 6:
  - **Settings > Shadows: Off / Low / High** (`[world] shadows`, default High). The world as the sun sees it, depth
    only, round the camera: High is a sharp near map (2048, 48 voxels round) and a wide one (2048, 200 round); Low one
    map (1024, 96 round). Trees, houses, walls, leaf cards (their clusters' shapes) and the smooth ground cast; plants
    don't (grass shaded itself all over). Soft edges (3 x 3 samples), the far map fading out at its edge, the maps
    moving with the camera in whole texels (no crawling), a little ahead of where it looks. The moon casts them at
    night, fainter; they fade out as the sun nears the horizon. Off is the old look (the hills' and clouds' shadows
    only, which stay with them on).
  - render/Shadows.h (`gShadows`); OpenGLRenderer `beginShadows` / `beginShadowLayer` / `drawShadow` / `endShadows`,
    drawn in main.cpp before the far land; the world's own shaders with `uShadowPass` (depth only, so swaying cards
    cast where they're drawn); read in shaders/terrainlight.glsl `sunLight()`, so the blocks, smooth ground, leaf
    cards, roofs and props all take them. None through portals (the maps are of round the camera). The shadow map is on
    texture unit 8 and the leaf cards moved from 6 to 9 (6 and 7 are the hills' maps: the same unit for two kinds of
    texture stops a draw). Script command `shadows 0|1|2` for comparison shots.
  - Not yet: characters casting (they're drawn by CharacterRenderer, outside the pass), colour grading.
- Leaf cards: canopies as a green cloud (2026-12-02, Claude; Eddie: "I was thinking of leaves more like in the game the witness. With those larger leaf textures with altered normals and the green cloud", with Kenney's Foliage Sprites: "make the cluster textures from parts ... grayscale and let the sprites be assigned a color"). ROADMAP "Rendering: the look" step 4:
  - **Settings > Leaves: Plain / Soft / Cards** (`[world] leaves`, default Cards). Cards: over each crown's outside, large cards (4.5-7 voxels) of leaf clusters, about 4 in 10 outside voxels, placed and turned by a hash of the voxel (stable; the same either side of a seam); their normals point out of the crown (from how the leaves round them lie), so it's lit as one rounded mass; wrap-around light, light through it toward the sun, darker deeper in; each card sways in the wind, more at its top and out in the open; edges crisp at any distance (alpha sharpened by its own slope). The leaf cubes under them are a dark solid core. Leaves stay voxels (chopping, collision, light). render/LeafCards.h, shaders/leaves.vert / .frag; blocks.toml `leaf_card` picks a block's cluster (leaves, birch: broad; willow, aspen: small; red oak: oak; the maples: maple; hanging moss keeps its cubes).
  - **The clusters**: tools/gen_leaf_cards.py scatters the pack's leaf shapes (and uses two of its own radial clusters) into 8 grey 256-pixel clusters with alpha, the shaded sprites' gradients kept as light and dark inside a clump: data/textures/leaf_cards.png (broad, oak, maple, needle, small, radial, radial2, sprig). Tinted in the game by the leaf block's own colour (its tile's average), so a re-coloured tree (autumn, blossom) needs no new art. The pack is in art/foliage (CC0); its grass tufts could replace the grass sprites later.
  - Soft (the in-between, also new tonight): leaf cubes with their picture twice the size, lit as a rounded canopy from the canopy data, swaying.
  - **Far forests in the wind**: the far view's forest canopy bobs and shimmers with gusts rolling downwind (shaders/far.vert / far.frag; the forest's cover in the vertex alpha). Far trees stay colour only (no cards far off): the far view tints forests with their trees' leaf colour already.
  - Tests: smooth_test (a ball crown gets cards over its outside, every card's light out of the ball, the same cards every time, the cubes under marked as the core, none with Plain or Soft).
- Rendering, overnight (2026-12-02, Claude; Eddie: "keep on going with the rest of the rendering checklist. As far as you can go"). ROADMAP "Rendering: the look"; every piece has a Settings choice back to how it was:
  - **Textures: Smooth far** (`[world] textures`): the atlas also as a 2D array, one mipmapped layer a tile with its own repeat and anisotropic filtering (render/AtlasTexture.h `buildTileArray`); block faces and the smooth ground sample it (shaders/chunk.frag, smooth.frag). Close up still crisp pixel art (nearest); far off it fades down instead of shimmering. See-through pixels take the tile's average colour first, so leaves don't darken far off. Sprites still use the atlas.
  - **Ambient occlusion on the smooth ground** (`[world] occlusion`): a byte a vertex from the density field: how much more solid there is round it (2 voxels out, and 4 along its slope four ways) than its own slope accounts for. Creases, hollows and the feet of walls darker; open ground untouched. Free at draw time.
  - **Ground meets walls and trunks**: the skin stopped a voxel short of a built block (a slit at its foot). Filled-in air now finds the ground up to 3 below it, and a block's bottom course standing on ground takes the skin, so the ground runs into the wall. The ground query ignores skin with a cube block sitting on it (a foot on a block stands on the block).
  - **Water: Waves** (`[world] water = 2`, the new default; your settings.toml says 1: pick it in Settings): the water's top is a grid of 2-voxel cells (render/Mesher.h `emitWaterTop`; each corner knows how much of the shore is round it and how deep it is, from voxels both sections at a seam see, so it never cracks), moved by four travelling waves set by the wind (shaders/waves.glsl), calmer near the shore, in shallows and along a river's flow. Lit from the waves' own slope: the sky reflected, more at a glancing look (Fresnel), the sun's glint, darker and less see-through deep, clear in the shallows, foam at the shore. Drawn in its own pass after everything solid, far to near (see-through to the bed), not in a portal's view's solid pass (there it's drawn with its section). Water's sides (falls, a pool's edge over lower ground) take the same colour.
  - **Sky: Painted** (`[world] sky`): Kenney's Skyboxes (art/skyboxes) cross-faded by the clock: night, morning (dawn and dusk), day (render/SkyBox.h; render/SkyState.h `skybox::weights`). Each one's painted sun or moon is found on loading and painted out from the sky round it, and the panorama turned each frame so where it was is where ours is (its light leans the right way); our sun, moon and glow drawn over it. The haze over the land takes the painting's horizon colours, so the far land fades into it.
  - **Glow** (`[world] glow`): the scene drawn into a float buffer (it can be brighter than white), then bloom (bright pass at half size, five levels down and back up) and a soft shoulder for highlights that leaves everything under 80% as it was (render/PostFx.h, shaders/post_*.frag: the first world shaders in their own files). Works with render scale.
  - Fixes on the way: the glass pass (and the new water pass) take this frame's camera again (a portal's view had left its own); the character edge buffer puts back the framebuffer it found.
  - Tests: smooth_test (occlusion: open ground untouched, a wall's foot darker; the ground runs up to a wall's face; the water grid: open and shore corners, depth, seam corners agree, off with Moving; the painted skies through a day: noon day, midnight night, dawn and dusk morning, always the whole sky, gentle). Checked in the game (starter island): textures far off, the painted sky at noon, dusk and night, waves, glow.
- Smooth ground: no light bands on slopes (2026-12-01, Claude; Eddie: "I'm noticing some banding at elevation changes ... the surface net textures definitely need a new way of interpreting our baked lighting"). The baked light is in 2-voxel cells and the ones inside the ground are dark; the skin's shader blended the 8 cells round each point evenly, so wherever the skin passed close to a buried cell it went darker: once a step, bands. It reads the open cells only now (shaders/smooth.frag `lightAt`), the cubes' own way of keeping buried cells out (they pin to the air cell in front of a face) done for a surface with no faces. Measured on an open slope (smooth_test): sky read 0.61 to 1.00 before, 1.00 everywhere now. Not a texture thing: it stays fixed when the painted textures come.
- Smooth ground: fixes for what Eddie saw (2026-12-01, Claude; Eddie: "certain angled slopes and single block towers poke out. Also I can see gaps between terrain and some trees"):
  - **Nothing pokes out**: ground voxels are never drawn as cubes now. Before, ground the averaging left outside the skin (a slope's edge on a diagonal, a one-block tower) stayed a cube and stuck out. Now every ground voxel is held inside the skin (`smooth::holdIn`): lightly if it nearly made it (slopes stay smooth), firmly if it's thin (a tower or a 1-wide dirt wall becomes a rounded lump of its own height, never gone). The ground query (feet, ragdolls) does the same.
  - **No gaps under trees**: the skin rounds off a slope's corners, so it can dip under the edge of a block standing on it (a trunk); that block's face toward the ground is drawn now wherever the ground isn't buried deep.
  - Tests: smooth_test (a one-block tower and a diagonal staircase: no cubes, every top voxel's middle under the skin; the 1-wide wall in the skin to its top; a trunk on a slope shows its base).
- Smooth ground, part 2: plants, feet and ragdolls on the drawn ground (2026-12-01, Claude; Eddie: "our ragdoll and animations need to collide with the mesh, but not the hitboxes"). ROADMAP "Rendering: the look" steps 1-2:
  - **Plants** (flowers, grass, reeds) stand on the skin, not the old block top: the mesher puts each one's lift in the sprite vertex's spare face bits (render/Mesher.h sprites; shaders/chunk.vert), taken from the drawn triangles under its middle (within 0.01 voxel).
  - **Asking where the drawn ground is**: `smooth::groundHeight` (render/SmoothMesher.h) works out the skin's height and slope under any point from the voxels round it, with the mesher's own sums, vertices and triangle split (`smooth::cubeVertex` shared by both): within 0.02 voxels on average of what's drawn. False where the ground is cubes (built blocks), so those stay as they were.
  - **Feet**: `CharacterAnimator::plantFeet` after the animation, for the player and characters near you (main.cpp `drawnGround`): each foot looks at the drawn ground under it; the body moves so the lower foot is on it (down or up), the other foot is lifted onto its own by hip pitch, hip roll and knee (solved by trying each joint, so it rises straight up without sliding), the sole kept level; eased, so steps don't pop. Not when flying, rolling, lying, knocked down or riding. Collision and hitboxes are unchanged: still the voxels.
  - **Ragdolls** lie on the drawn ground: `VoxelPhysics::drawnGround` (set by the game when Ground is Smooth) is asked after the voxel collision, and a part sunk below the skin comes up onto it, sliding along its slope.
  - Tests: smooth_test (flowers on a slope within 0.01 of the skin; the query against the real triangles on hills; a brick block gives no answer), anim_test (a foot on drawn ground 0.6 higher lifts onto it straight up, the other stays; both lower: the body comes down; off it, back to the voxels), ragdoll_test (a knocked-down body lies on ground drawn 0.6 above the voxels).
- Docs: the valley rebuild handed off (2026-12-01, Claude; Eddie: "give another agent a task to rebuild the valley with these principles in mind"). HANDOFF.md "OPEN TASK": a middle scale with declared padding, the erosion filter, one owner for water, a planning layer for sites and trails (a toggle; destroyed stays destroyed; never half a site), reach declared once. ROADMAP "Terrain (planned)": notes on runevision's erosion filter, natural paths and LayerProcGen.
- Smooth ground, step 1 of the rendering plan (2026-12-01, Claude; Eddie: "surface netting on the terrain ... on all the blocks we use for our ground ... purely rendering. We should be able to go back to a simple rendering for testing"). ROADMAP "Rendering: the look":
  - **Settings > Ground: Blocky / Smooth** (settings.toml `[world] ground`). Smooth: the ground blocks (blocks.toml `smooth = true`: grass, dirt, sand, stone, gravel, snow, the sandstones and limestones, moss, mud, ash ...) are drawn as one skin instead of cubes. Drawing only: still voxels to walk on, mine, light and save.
  - How (render/SmoothMesher.h): what's solid round a section (3 voxels into all 26 neighbours) is averaged over 5 x 5 x 5, and surface nets skin it where that crosses half. A flat floor lands exactly where the cube tops were; steps become slopes; neighbouring sections' skins meet without a crack. Built blocks (bricks, logs, planks) stay cubes and the ground runs up to them; ground too thin to survive the averaging (a 1-wide dirt wall) stays cubes too.
  - Its own shader (shaders/smooth.vert / .frag): triplanar (a block's top texture on the flat, its under texture as it steepens: grass turns to dirt on a bank), up to 8 materials a section blended by weight (grass fades into sand over a few voxels), lit like the cubes (baked light, canopy, sun and terrain shadows, clouds, haze: shaders/fog.glsl now shared). Shared vertices (indexed, 16-bit where it fits): about 0.9 MB for a hilly section.
  - Edits remesh only what they can reach: their own sections, and neighbouring sections and columns (diagonals too) only within 3 voxels of their side (ChunkManager::markDirtyBox; before: always the column and its four sides).
  - Still to come: painted ground textures (the atlas tiles stand in), plants and grass sitting on the skin, the characters' feet and ragdolls on it (step 2), merging flat stretches (fewer triangles), the far terrain matching.
  - The Kenney Skyboxes (CC0, both packs) are in art/skyboxes for step 7.
  - Script: `ground 0|1` (compare shots). Checked in the game: a classic world (seed 42), the forest floor one skin, trees and roots meeting it, no gaps.
  - Tests: smooth_test (flat ground exact; Blocky gives cubes; a hilly section's triangles face out; seams east and north match; grass and sand blend; a thin dirt wall and bricks stay cubes; edits remesh what they reach; under 60 ms a hilly section).
- The ATV: fighting from the saddle, tricks, music, and a better feel (2026-12-01, Claude; Eddie: "weapons usable like in elden ring on a horse", "a simple trick/emote button", "holding up on d pad to bring up the mp3 player menu", "it does seem to get stuck on small bumps in terrain ... it seems to roll super easy in the air"). Steps 5-7 of 8 (ROADMAP "The ATV"):
  - **Mounted combat** (Simulation::rideTick): RB / RT swing as on foot, to the side you're steering toward (ahead when straight; Player::rideSide); speed adds up to 75% to the hit (CombatHits RIDE_BONUS, Human::rideSpeed); spells and items cast as on foot. **Ramming**: riding into someone at 30+ vox/s hurts them, more the faster.
  - **The trick button** (L3 / Ctrl; sim/Atv.h atvTricks): in the air a trick, the next of Superman, Can-Can, No-Hander, Heel Clicker (the rider's pose a clip from the packs, lifted off the seat), one at a time; land with the trick finished and the jump scores (points per trick x tricks, plus air time: "Landed 2 tricks: +830"); land mid-trick and it's a bail: nothing scored, the rider thrown. On the ground: moving, a wheelie; standing, an emote (Celebration). The rider's ordinary pose is Driving_Loop now.
  - **The MP3 player while riding**: hold D-pad up (or the up arrow) for its menu, no need to hold the player; the D-pad is the music's while riding. **ATV speakers**: in Output, the ATV you're on is listed; choose it and the music plays from the ATV (heard round it, like a paired radio); it unpairs when the ATV's gone.
  - **Feel**: the wheels are round to the ground (an edge ahead lifts a wheel before it gets there), so it rolls up 3-4 voxel steps instead of stopping dead; steps up to 4 ride as a ramp; low down, only ground rising more than 5 above the wheels is a wall, so a step met just after landing (springs squashed) or a bank beside it (where it used to stop dead in the game) doesn't stop it; a tree or a cliff still does. In the air the rider keeps it steady: a roll is brought back level and a pitch spin dies away unless you lean.
  - Tests: atv_test (a swing to the side you steer, hits a bandit; ramming hurts; recast is new at full health; wrecked: gone and off it; tricks scored, a bail when landing mid-trick, a wheelie, an emote; 3 and 4 voxel steps slow and fast, a step just after landing, a bank beside it; a twisted take-off lands level, a spin steadies, leaning still tips it). Checked in the game: a drive across a classic world (seed 42) that used to stop dead at a bank now runs on at full speed until a cliff throws the rider.
- An ATV to ride, called by the Spectral ATV spell (2026-12-01, Claude; Eddie: "remake the atv for our engine ... mountable ... tricks", "a spectral atv spell", "the left stick should control the wheels, but still need the a button for gas. The stick in reverse plus a could be the reverse", "ATV can be wrecked, but it is always summoned with full health"). Steps 1-3 of 8 (ROADMAP "The ATV"):
  - **Driving** (sim/Atv.h, our own code, tuned for the feel, nothing from the PS2 game): a body on four springs over voxel ground (each wheel reads the column under it, a hillside's voxel steps smoothed into a ramp, a real ledge stays sharp), so it bounces, pitches and rolls with the land and lands jumps; gas up to 140 vox/s (about 32 mph; a sprint is 60), coasting, braking, reverse; bicycle steering, sharper slow, gentler fast, leaning out of turns; a little drift; downhill it rolls on its own. **Hop**: hold to load the springs, let go to spring up (a tap: a small hop). **Air**: the stick leans it nose up / down and turns it a little. **Crashes**: a wall hit hard, a landing on its side or back, a long fall hurt it and throw the rider (limp for a moment); 100 health, at 0 it's wrecked (dust and a flash) and gone.
  - **Controls**: controller: left stick steers (and leans), A gas, stick back + A reverse, stick back alone brakes, LB hop; keys: W gas, S brake (with W: reverse), A / D steer, Space hop. Interact gets on (within reach of the seat; "ATV  E: ride") and off. The camera goes third person, further back and higher, and swings round behind it as it goes (look about freely; it drifts back). The rider sits (Sitting_Idle_Loop).
  - **Spectral ATV** (spells.toml spectral_atv: summon = "atv"; items.toml book_spectral_atv, id 1415): calls your own ATV in a burst of ghost light, always new and at full health; the old one goes. On the ground only, 5 s cooldown. In the starter kit (and the player kit). One per player; not saved (call it again in a new world).
  - **The model** (render/AtvModel.h, drawn by PropRenderer): a voxel ATV, red fenders, black seat and tyres, metal frame, racks and bars, headlights; the wheels turn with the steering, spin, and hang on their springs.
  - Tests: atv_test (rests on its springs, top speed, brakes, reverse, coasts, turns and leans, climbs a voxel hillside smoothly and rolls back down, stops at a wall and is hurt, rides over a kerb, jumps a ramp and lands, the hop loads and springs, a tap hops less, landing on its back throws the rider, wrecked at 0). Checked in the game: summoned, ridden, steered, hopped about 10 voxels, stopped by trees and a rocky bank. Script: `atv summon | mount | off | drive <frames> <gas> <steer> <lean> <hop> | stat`.
  - Also: the River Valley's gate is a seamless portal now, like the dungeons' (Portals.h syncGates: a trip world's gate home is linked once both worlds are open; built while the far side is only watched). Not yet tried in the game.
- The River Valley's climb, and more real-looking land (2026-12-01, Claude; Eddie: "Dying just returns players to the last bonfire. Players can move between worlds freely. We should make this one expire just like the dungeon. Maybe give it 2 hours", "No boss fight", "no trailhead traders", "more terrain layers to the climb ... Or something like the northeast. Just a bit more real looking"):
  - **Four tiers** up the river (worldgen/ValleyGenerator.h `climbTier`, Chart::tierAt with 4): the Foothills at the gate, the Woods, the Highlands, the Headwaters (the upper river and the lake).
  - **Fish by tier** (fish.toml `tiers`, Fishing.h Spot::tier): brook trout (woods, highlands), cutthroat trout (woods up), arctic grayling and bull trout (highlands up), and the legendary **golden trout** in the headwaters lake by day. Items 1727-1731, roasted 1827-1831 (tools/gen_roasted_fish.py). The journal hints where ("high up the River Valley"). The valley's water is the river or the lake (ValleyGenerator::waterKindAt).
  - **Bonfires**: one at the start of each tier, by the river. Rest there (E): healed, and it's where you come back when you die. Kept while you go home and come back (main.cpp `restSpots`, per world, this session).
  - **Danger by tier** (ValleyGenerator::sites, GameSession::tickValley; structures.toml): slime dens low down, a bandit camp in the woods, Highland Camps (bandits and a swordsman) and graves higher, a Headwaters Camp (swordsmen) by the lake. Placed as you come near, kept in sky.dat.
  - **2 hours**: portals.toml river_valley minutes = 120 (the warnings as before); no boss, nothing closes it early.
  - **Land** (worldgen/ValleyChart.h `erode`): rain erosion (droplets) carves gullies and ravines into the mountain sides and sharpens the ridges, capped so it never buries the valley or moves the lake; foothills and spurs on the valley floor; the benches wander instead of running straight across. Steep ground is bare rock, mossy in the woods and lichened up high; the river runs through rocky gorges round its waterfalls and here and there higher up. (Northeast-style first, per Eddie; a Montana limestone-canyon style is an idea for later.)
  - Tests: valley_test "the climb" (tiers rise 1-4 up the river, a bonfire per tier in order, dry and by the water, camps on the water, 2 hours, erosion adds detail but keeps the lake and river), fishing_test (the climb's fish only up the valley, the golden trout only in the headwaters lake). Checked in the game: the sites appear, a bandit comes out of the woods camp, resting then dying brings you back to the bonfire. Script: `die`.
- Audiobooks on the MP3 player, and https (2026-12-01, Claude; Eddie: "in audio books put all those in a fishing section. I also want a classics page ... the aenedid, dante, Gilgamesh, odyssey, the plato one that discussed atlantis, the prince", "a category for things like the sorrows of young werther. Somekind of peaceful companion"):
  - **Audiobooks** (data/registry/audiobooks.toml): 24 LibriVox books (public domain recordings, safe to ship) on three shelves. **Fishing**: The Compleat Angler, Captains Courageous, Tales of the Fish Patrol, Huckleberry Finn, Life on the Mississippi, Moby Dick, Twenty Thousand Leagues, Treasure Island, Robinson Crusoe, Walden, Three Men in a Boat. **Classics**: Gilgamesh (Budge's book: the tablets, then the epic), the Iliad, the Odyssey, the Aeneid, the Divine Comedy, Timaeus and Critias (Atlantis), Beowulf, The Prince. **Quiet Company**: Werther, The Wind in the Willows (read in a whisper), Meditations, The Prophet. Each feed checked by hand against librivox.org.
  - On the player: Audiobooks -> shelf -> book -> chapters (fetched from the book's RSS feed when you open it); chapters play one after another; up / down in Now Playing skip chapters; the time in the chapter shows. Where you stopped is kept per book (saves/audiobook_bookmarks.txt) and "Resume" tops the chapter list; a resumed chapter asks for a byte range (LibriVox files are 64 kbit/s), or skips ahead if the server won't.
  - **https** (audio/Net.h / Net.cpp, new): WinHTTP on Windows (the system's certificates and proxy), OpenSSL elsewhere; redirects across http / https, chunked replies, certificates always checked. Radio stations can be https now too. MusicStream uses it (no sockets of its own any more) and knows its position. audio/Rss.h reads feeds (ready for podcasts).
  - Tests: sound_test "audiobooks" (feed parsing, the shelves, bookmarks) and "the network" (a server of its own on localhost: a feed, a redirect, a chunked reply, a chapter resumed by byte range and by skipping, https with a test-only certificate in tests/data/test_localhost.*, an untrusted certificate refused, the player opening a book). Script: `mp3 addbook <feed>`, `mp3 book <n> [chapter]`.
  - Needs a CMake re-configure (new Net.cpp; winhttp on Windows). Not tried here against librivox.org / archive.org (no internet in the cloud session).
- More radio stations, and a D-pad on the MP3 player (2026-11-30, Claude; Eddie: "let's add these 5", "the radio Paradise Rock channel. And the German game one", "a southern bayou", "a glyph similar to a controller dpad. More obvious"):
  - **Stations** (radio_stations.toml, now 14): SomaFM's Folk Forward, Heavyweight Reggae, Left Coast 70s, Seven Inch Soul and Tiki Time; **WWOZ New Orleans** (jazz, blues, Cajun, zydeco: the bayou, second on the list after Boot Liquor); KEXP Seattle (a .pls); Radio Paradise Rock (may answer https only: the player says so until https is supported); Klassik Radio Games (orchestral game music). What ships: stations that run their own licensed broadcast and publish links for outside players (the file's header says so); your own go in the same file.
  - **The D-pad**: the MP3 player's click wheel is a D-pad now, an arrow on each arm, the one pressed lit, and beside each what it does on this screen (close / open, back / play, prev / next, louder / quieter). Moved up clear of the health bars.
  - Fixed: the `mp3` script command had been swallowed into `charscreen` (testing only; the game itself was fine).
- 45 new eye styles from the eye mock-up sheets, a makeup colour, and any eye or makeup colour (2026-11-30, Claude; Eddie: "I want to use these for the characters. We need to filter duplicate designs and make it so we can select a custom eye color and makeup color"):
  - **The sheets** (art/eye_sheets/sheet01..20.jpg, from another agent's mock-ups): 566 eyes in all, most the same design in other colours or as a left / right pair. One copy of each design kept: **45 styles** (Bold Round … Dragon Glare), after the 19 hand-painted ones (which aren't touched). One dropped as unreadable at face size (a tiny hooded one); mouths and the grey expression rows weren't eyes.
  - **tools/import_eye_sheets.py** (the list of kept designs and where each is on its sheet; run it again after changing it): splits each eye into its line work and whites (as painted), its **iris** (a brightness map: the eye colour) and its **makeup** (lids, blush, hearts, stars, sparkles beside the eye: a brightness map in the makeup colour), shrinks it to the face's size, mirrors it for the other eye, draws closed and happy lashes for blinks and winks, and writes the rows into every pack's face_eyes.png, face_iris.png, face_brows.png (the Anime style's brows where a design has none of its own) and the new **face_makeup.png**. `--preview` writes art/eye_sheets/preview.png: every new style as the game draws it, in four colourings.
  - **Makeup** (Appearance `makeup`, `makeupOn`; saved as `look_makeup` / `look_makeupoff`, so favourites and servers carry it; palettes.toml `makeup`): FaceComposer tints face_makeup.png with it. The hand-painted styles have none.
  - **The creator's Face tab**: Eyes is a `< Sparkle (32/64) >` stepper now (too many for buttons); Eye colour and the new Makeup colour each have their swatches plus **Hue / Sat. / Light** sliders for any colour at all; Makeup On / Off.
  - Script testing: `charscreen <tab> [eyeStyle] [eye r g b] [makeup r g b | off]`.
  - Test: icon_test "faces: the eye-sheet styles" (every pack's atlases have a row per style; iris and lids take their colours; makeup off takes the lids away; the hand-painted styles are unchanged; it saves). icon_test now builds ResourcePack.cpp and stb_image.cpp in (CMake).
- The MP3 player, internet radio and the radio (2026-11-30, Claude; Eddie: "an mp3 player item ... simple ipod like controls using only the d pad ... select a list of stations ... adjust volume ... a radio object ... that will output the mp3 player sound there instead of playing from the player. Like a Bluetooth device", "boot liquor as the default station"):
  - **MP3 Player** (item `mp3_player`, `tool = "mp3_player"`, a little white player with a screen and click wheel in hand, data/models/held/mp3_player.vxm from tools/gen_held_models.py; in the Starter Island kit, 60 coins at Tackle & Trade): use it (either use button) and an iPod-style player comes up at the left (screen, click wheel); the game goes on. D-pad only (arrow keys on a keyboard): up / down move (in Volume louder / quieter, in Now Playing the next / previous station or song), right chooses (in Now Playing play / stop), left goes back and puts it away from the top. While it's up the D-pad is the player's (`InputManager::setDpadTaken`). Menus: Now Playing (the station, the song from its metadata, connecting / buffering / playing / the error), Stations, My Music, Volume, Output. Plays only while you carry one.
  - **Internet radio** (data/registry/radio_stations.toml, the first the default: SomaFM's **Boot Liquor**, then Groove Salad, Secret Agent, Indie Pop Rocks!, Drone Zone; add your own): http:// MP3 streams the way Euro Truck Simulator's radio takes them; .pls / .m3u links followed to their first stream; redirects followed; the song title from the station's ICY metadata. Not yet: https links and AAC stations (each says so on the player). audio/MusicStream.cpp (sockets; MP3 decoding through miniaudio's decoder, on its own thread per station so a slow one never holds the game up), audio/StreamParse.h (links, replies, metadata, playlists), audio/PcmFeed.h (the decoded sound, resampled for the mixer).
  - **My Music**: your own .mp3 / .flac / .wav files in the `music/` folder (made on first use; git ignores what you put there), in order, on to the next at the end.
  - **The Radio** (structure `radio`, station `radio`: a wooden set with speakers, an amber dial and a handle, 10 planks; one stands by the Starter Island's bonfire): E pairs your MP3 player with it and the music comes from the radio, placed in the world like any sound (louder near it, muffled through walls); E again (or Output > Your ears) unpairs. Pairing with nothing on starts the default station. A radio that's broken or left behind in another world unpairs.
  - **Volume**: the player's own (its Volume screen, kept in settings.toml `[sound] mp3_player`) under a new **Music** slider (Settings > Sound; the `Music` sound bus).
  - Single player sound only for now: on a server you hear your own player and radio, nobody else does.
  - Script testing: `mp3 open|up|down|left|right|url <link>|stat|look`.
  - Tests: sound_test "internet radio: the text side", "music: the feed and the decoders" (tests/data/tone.mp3, 2 s, made with ffmpeg); tried in game against a pretend ICY station on localhost (redirect, .pls, metadata).
- The trade menu and the trade chest (2026-11-30, Claude; Eddie: "a fishing trade menu ... make an interactive object trigger the trade menu like a chest"):
  - **Trade Chest** (structure `trade_chest`, station `trade`, `trader = "fishing"`; placeable like the other stations, 25 planks): E opens the trade menu. One stands beside the fish market on the Starter Island (`GameSession::tickStarter`, kept in sky.dat).
  - **The trade menu** (ui/TradeScreen.h): Buy and Sell tabs, your coins at the top. Buy: the trader's stock, the price each, Buy 1 / Buy 5 (greyed when you can't afford it), "you have N". Sell: what it takes from you (not what's equipped), Sell 1 / Sell all, "Sell the catch".
  - **Traders** (data/registry/traders.toml, game/Trade.h): a stock list (never runs out for now), `markup` (stock costs value x this; `price` sets one outright), `buys` ("catch", "all", "none") and `pays`. The first, "Tackle & Trade": rod, grappling hook, bread, baked potato, roasted perch / trout / salmon, leather cap and boots, wooden shield; buys the catch at full value. F6 reloads it.
  - Script testing: `station trade`, `tradetab 0|1`.
  - Test: fishing_test "trading".
- The fish journal; the gate opens onto the River Valley (2026-11-30, Claude; Eddie: "procede with next steps for fishing"):
  - **Fish Journal** (pause menu, also the inventory's left panel on a pad): every entry of the fish table, a row each. Caught: its name, rarity, how many, your biggest against the size it runs to, the waters it came out of. Not yet: "???" with where (and when) it bites as the hint. Two tabs, Fish and Other (junk and chests); "4 of 17 fish found". The catch card says "new in your journal!" on a first catch and "your biggest yet!" on a record. Kept with the player (`journal=` lines in the player file), never in a world (game/Journal.h, ui/JournalScreen.h).
  - **Destinations at the gate**: portals.toml's `[[dungeon]]` entries can be other world types now; the first is **River Valley** (`type = "valley"`, 90 minutes). Open it at the Starter Island's gate ("Where will you open it onto?"), walk through: a fresh valley, you step out by the river facing up it, the gate home behind you in the gap. A destination has no portal room: its gate home stands where its world type puts it (`gateSite`; the valley's: the flattest dry spot a little way down the river from the spawn), turned to face the spawn, always open; walk in to go home (game/Portals.h `tripGate`). Die there and you get up by that gate (or at a bonfire there you rested at). The crypt is still on the list.
  - Script testing: `journal [0|1]`, `journallog <item> <inches> <water>`, `portal tp look` / `portal tp in`.
  - Tests: fishing_test "the fish journal", valley_test "the gate home".
- Coins, prices, the fish market and the bank (2026-11-30, Claude; Eddie: "designate a default price value in the table. We can create dynamic prices later", "player specific banks and bank chests", "infinite size"):
  - **Prices**: every item has a `value` in coins (items.toml; an item without one takes the file's top-level `default_value = 1`; blocks are 0). Gear and junk priced by hand; fish by rarity (3 / 8 / 20 / 60) and roasted fish at 1.5x, written by tools/gen_roasted_fish.py. Fixed prices for now; traders' mark-ups and size come later.
  - **Coins**: the `coin` item (id 1900, stacks to 9999).
  - **The fish market** (structure `fish_market`, station `market`: a stall with a striped awning on the grass south of the Starter Island's lake, `market` in starter_island.toml): E opens it; sell one, all of a kind, or the whole catch (fish, roasted fish, junk, treasure). It doesn't buy tools, spellbooks or what you have equipped, so the starting kit can't be sold by mistake (game/Market.h `fishMarketBuys`, ui/MarketScreen.h).
  - **The bank** (structure `bank_chest`, station `bank`: an iron-bound chest on the home's ground floor): your own storage, kept in the player file (`bank=` lines), every bank chest shows the same one; no size limit (64-bit counts per item). Your pack and the bank side by side, In / Out one or all, "Bank the catch", "Bank coins" (ui/BankScreen.h). Not on servers yet (a server's screens come later).
  - Both are placed once by `GameSession::tickStarter` (sky.dat remembers). Script testing: `station <name>` (E on the nearest station of that kind).
  - Test: fishing_test "prices, selling and the bank".
- Fishing: chests, the lakebed, biome and tagged spots; food slots and roasting (2026-11-30, Claude; Eddie: "a small preview of the water below in our fishing window", "chests to be determined by the fish loot table", "biome specific tables ... override this with tagged blocks", "a roasted variation ... use food similarly to valheim as a temporary stat buff", "raw fish should be inedible", "4 [slots]"):
  - **Chests on the fish table**: fish.toml `[[chest]]` entries (Sunken Chest, Old Strongbox) are picked by weight with the fish and junk. Hooked, it lies on the bottom; hold reel with the arc on it to drag it in toward the middle (it doesn't swim; off the arc it doesn't move; let go and it settles back, and empty, the line slips). Landed, it rolls its loot table (loot.toml sunken_chest, sunken_strongbox) into your pack, listed on the catch card.
  - **The lakebed in the reel window**: sand, gravel, rocks, weed and deep patches from noise seeded by the bobber's voxel (the same spot looks the same; only the look, what bites is the table's), coloured by the water (sea, river, swamp, lake, pool), the water and a slow shimmer over it; fish throw a shadow on it; a dragged chest leaves a furrow.
  - **Where it bites**: every entry may say `biomes` (a biome's key, "forest_lake", or its group, "water") and `tags`; the spot is read once where the bobber lands (game/Fishing.h Spot: the water kind, the biome under it, the `fish_tag` of blocks within a few voxels, blocks.toml). A tagged spot's entries take over. Fish also have `name`, `family` (prices live in items.toml, below). The Starter Island's lake fishes as a lake and its stream as a river (it used to be the sky world's "pool").
  - **Food slots, like Valheim**: a meal (`food = { health, stamina, regen, duration }`) raises max health and max stamina and brings health back while it lasts, fading over its last 30%; 4 slots, never the same meal twice at once (a fading slot makes room). A row of squares with time bars over the health bar. Base health unchanged. Meals keep through a save. The old foods (`heal`, `buff`) work as before. (Fixed on the way: regen capped health at 100, not the body's own max.)
  - **Roasting**: raw fish is no longer food; every fish has a roasted version (`roasts_to`; tools/gen_roasted_fish.py writes them into items.toml: the fish's id + 100, its colour browned, a meal by its rarity). Resting at a bonfire (E) opens the roasting menu when you carry anything that roasts; a campfire opens it too. Roast one, all of a kind, or everything; nothing to time, nothing burns (game/Roasting.h, ui/RoastScreen.h).
  - Script testing: `fishreel chest`, `rest` (E on the nearest bonfire or bed).
  - Tests: fishing_test "spots", "chests", "roasting and meals".
- Valley worlds (2026-11-29, Claude; Eddie: "a new world type that generates like this", from the Headwater Valley Lab mockup):
  - **New World > Type > Valley**: a 24 x 24 chunk valley ringed by mountains, with a gap in the south (the gate). A river winds from the gate up terraced benches to a high lake, with waterfalls where it drops off a bench and tributaries coming down from the rim. You start on the bank near the gate; the way on is up the river.
  - **The chart** (worldgen/ValleyChart.h, the lab's generator in C++): the rim and benches from noise, the lake by priority flood, the river by A* over the land with a winding channel term, its level running down (falls where it drops), tributaries, then Voronoi cells with Lloyd relaxation given biomes by height, slope, wetness and how far down the river they are: snow peaks, crags, highland heath, pine forest, old wood, birch glade, meadow, dry scrub, fen, lakeshore.
  - **The columns** (worldgen/ValleyGenerator.h): the chart's height plus finer detail, rivers cut from their segments (bed, banks, a lip so water never stands above the dry ground beside it), the lake with a shore (land lower than the lake rises to it over about 70 voxels, from a distance-to-lake field, instead of a dike), top blocks by biome and slope, a snow line, and trees and decorations by biome from the island's sets (no trees in or beside water).
  - **The New World menu**: the type row is two rows of four now (eight types with the Starter Island; on the buttons Starter Island shows as "Starter", Mushroom Islands as "Mushroom"); Create World and Back moved under the preview, so the options have the whole left column (Portal used to run under Create World on Island worlds); a Valley preview draws the chart with its river, tributaries, waterfalls and gate.
  - Script `newvalley <name> <seed>`; the server takes `new_world valley`.
  - Test: valley_test (8 seeds: the rim, the lake's size, the river from the lake to the gate, levels never rising, falls, six or more biomes; seed 42's columns: water in the lake and river, the climb, no water walls, no dike round the lake, a dry spawn by the river, chunks and trees).
- The Starter Island world type (2026-11-29, Claude; Eddie: "a floating island with a lake and a shack and a portal ... the starting area", "a pregenerated home", "the healing spell fire bolt sword and fishing rod ... and the grapple hook"; mockup approved on the canvas "Starter Island map"):
  - **New World > Type > Starter Island** (first in the list; `newworld <name> <seed> starter` in scripts; a server's `new_world = "starter"`). worldgen/StarterGenerator.h, built on the sky world's island shapes (SkyGenerator: floats over the void, falling in kills), its layout in data/worlds/starter_island.toml: one island about 256 voxels (85 ft) across, a few small islands far off for the view.
  - Always there, where the layout's `[starter]` table puts them: a lake (sand shore, 7 deep in the middle) with a dock; a **home built for you** (homegen, small single, the birch_lodge palette, its front to the lake; a plan, so the hammer can change it later); the **bonfire** you start beside; the **portal gate** on a stone-brick rise to the north (`TerrainGenerator::gateSite`: a world type can place the main world's gate); gravel paths between them; a meadow left open; trees round the rim; the lake's stream running off the south-east edge. The seed changes the outline, the lake's shore and the trees. The home and bonfire are built once the ground loads (`GameSession::tickStarter`, kept in sky.dat).
  - Its own **starting kit** (kits.toml `[starter]`): iron sword, fishing rod, the healing spell (book_mending), Fire Bolt (book_firebolt), grappling hook. No building tools.
  - Roaming enemies off by default (a safe hub). The gate opens the crypt for now (the River Valley destination comes with the valley world type).
  - The New World screen draws it from its own generator (`StarterGenerator::preview`): the island chart's colours and hill shading, Spawn, home and Portal marked.
  - SkyGenerator layouts take `wobble` per island (how far its outline wanders).
  - Tests: sky_test "the starter island" (20 seeds: every place on the island, the home's lot flat, the lake holds water, the gate on the rise, the stream off the edge, trees round the rim and none on the places; the spawn by the bonfire; the preview; the kit).
- The running heavy (2026-11-29, Claude; Eddie: "charge a heavy attack while running ... a different heavy attack than the standing heavy. Releasing the heavy button should stop the players run and unleash the charged attack. There also should be a weaker version for when it's not charged"):
  - A player's heavy pressed while running (18+ vox/s along the ground, sprinting too) starts a charge instead of an attack (`Human::runCharge`, `combat::runCharge`); the run goes on, the upper body holding the charged attack's wind-up (blade low, trailing). Let go: under 0.35 s (`RUN_CHARGE_MIN`) the **Dash Slash** (Sword_Dash, quick, staggers), past it the **Rushing Cleave** (Sword_Heavy_A + its recovery, a big lunge, armoured, up to 1.8× damage and poise at a full 0.8 s more). Either stops the run (no sprint carry). A roll, jump or hit drops the charge.
  - movesets.toml: `run_heavy`, `run_heavy_charged` on a moveset (the sword's: sword_run_heavy, sword_run_charged). Other weapons have none yet and keep their plain heavy while running.
  - The combo display shows the charge: which one letting go now gives, a bar with a mark where the charged one starts, "let go to strike".
  - Players only: NPCs keep their own heavies (bandits using it chased a flying player round and never left: roaming_test). Likewise the juggle help (air homing, rising together, the chase) is for players' swings; NPC air swings lurch straight as before.
  - Tests: hit_test "the running heavy" (tap: Dash Slash; held: charges as the run goes on, then a full Rushing Cleave; from a sprint; the run stops; the charged one hits ~3× harder; standing still: the Heavy Slash).
- Easier juggles, jumps in the combo display, button picture styles (2026-11-29, Claude; Eddie: "it should be easier to hit and juggle enemies put in the air", "Jumps should also show up next to the other combos", "options for xbox or PlayStation style glyphs"):
  - **Air swings home in**: Simulation::aimAttacks now gives air lights a target too: a foe, or any body up in the air, within ±75° and 24 voxels beyond reach, high or low (`AIR_AIM_*`). It keeps tracking it through the hit window, and the lurch flies to the blade's reach of it and level with it (`AIR_HOME_SPEED`, `AIR_HOME_RISE`), instead of straight ahead along the camera.
  - **The launch goes up**: the Rising Cut's push away is cut to 15% (`LAUNCH_SHOVE`, its shove and its knock), so the body hangs where a jump meets it (2 voxels across instead of drifting away).
  - **Rising together**: an air light that hits lifts the attacker as much as the body it hit (`AIR_HIT_POP`) and gives its air swing back, so the air chain goes round again (Air Slash, Air Cross, Air Slash ...) until the juggle's fade and 5-hit cap end it.
  - **Chase jump** (Settings > Chase jump, on by default; `[game] chase_jump`): a jump within 0.9 s of a launch landing leaps after the body, to peak just above it beside it (`CHASE_*`; `Human::chaseId/chaseAt/chaseTime`, kept current by Simulation).
  - **Jumps in the combo display**: a jump during a combo shows as the jump button in the chain ('J' in `Human::comboInputs`). In the air with the swing back, the next-light hint shows Air Slash.
  - **Button pictures** (Settings > Button pictures: Auto / Xbox / PlayStation / Positions; `[controls] pad_glyphs`): new sheets data/ui/pad_glyphs_xbox.png (coloured A B X Y, LB RB LT RT, VIEW / MENU) and pad_glyphs_ps.png (cross, circle, square, triangle, L1 R1 L2 R2, CREATE / OPTIONS), letters and shapes only. Auto goes by the controller's name: PlayStation pads get PlayStation pictures, Switch pads the positions style (the old one), anything else Xbox. tools/gen_pad_glyphs.py makes all three.
  - Tests: hit_test "juggles" (launch, chase jump, 5 air hits; the launch doesn't push it off; without the chase jump the air swings still home in; the jump in the inputs).
- Combat fixes from Eddie's play (2026-11-29, Claude; "I can not use the heavy air after using light air. Also the roll is still awkward"):
  - **The plunge after an air light**: one air swing per jump still, but heavy plunges any time in the air (it's the way down), also after an air chain is over. Presses are kept from the start of a swing (the last one wins), not only from its hit window, so an early press isn't lost. The combo display shows the follow-ups dim while they can be pressed and lit once one is queued.
  - **The roll**: a roll across where the body faces is now a side hop (UAL1 Dodge_Left / Dodge_Right, the body keeps facing); forward and back are a somersault with the body turned into it (it used to play a forward roll sliding sideways or backwards, since the player always faces the camera). Only the dodge part of each clip plays (anim_map `roll_span`, `dodge_span`: the stand-up after was being squeezed in at 3× speed), and it bursts off and eases out (`Human::ROLL_EASE`) over the same distance, instead of a constant slide. Tests: hit_test "rolls", combat_test (the plunge after the air chain, an early press kept).
- Sword combos, air combat and the combo display (2026-11-29, Claude; Eddie: "some combos with the sword and air attacks", "I would like the current combo info to be displayed on screen so the player can learn what they are doing"):
  - **Branching combos**: an attack can name what a light and a heavy press lead to (movesets.toml `next_light`, `next_heavy`; with `display` names and `desc`). A press once the swing's hit window opens is kept (the queue now takes heavies, and presses during a hit-stop are no longer lost: `combat::queueCombo`); at `combo_from` the chain goes on.
  - **The sword's tree** (on UAL2's split sword clips): light Slash > Cross Cut > Sweeping Cut (stumbles), round again; heavy after Slash: **Rising Cut** (Sword_UpperCut, launches; jump after it), after Cross Cut: **Cleave**, after Sweeping Cut: **Crushing Blow** (knocks down). Heavy from a stand: **Heavy Slash** (the overhead chop, charges) > Cleave > Crushing Blow. In the air: **Air Slash** > **Air Cross**, either > Plunge. The plain heavy now staggers instead of launching (the launch is Slash > heavy).
  - **Recovery clips**: anim_map `[attacks]` takes `rec = "Clip_Rec"`; the swing plays to its end at the strike's pace after the hit window, then the recovery fills the rest (AnimMap::attackSample). A combo cuts in before it.
  - Left out: Sword_Light_A and Sword_Heavy_A lean so far in that the blade passes beyond anyone standing close (they missed a dummy or player 4-6 voxels away); Light_D, Heavy_D and the ground pound have no clear strike.
  - **Air reactions**: a launched body plays LiftAir (whole body), a juggle hit LiftAir_Hit_L/R by side, then LiftAir_Fall_Air_Loop (anim_map `[reactions]` `launch`, `air_hit_l/r`, `air_fall`). **Juggles run down**: each air hit pops it up 15% less (`JUGGLE_FADE`) and gravity climbs back toward normal (`JUGGLE_SINK`), on top of the 5-hit cap.
  - **The combo display** (ui/ComboView.h): left of centre while attacking and a moment after: the buttons pressed so far (controller pictures or keys), the move's name, the light and heavy follow-ups by name (lit once a press would be kept, dim before), the hit count from 2, and "Launched!". Settings > Game: Combo display (Full / Counter only / Off; `[game] combo_display`). Body: `Human::comboInputs`, `comboHits`, `comboLaunched`, `comboIdle` (a combo ends after 1 s without attacking).
  - Tests: combat_test "branching combos" (L L L L, L H, L L H, H H H, the air chain, the inputs and hit count); hit_test's launch now goes Slash > Rising Cut, every new attack's strike mark checked. `STRIKE_PATH=1` with `STRIKE_PROFILE=<clips>` prints the blade tip's path.
  - Script testing: `equip <item>` (a weapon into loadout 1), `VOXELRPG_FIXED_DT=<s>` (a fixed step a frame, so scripted presses land at the same game time however slowly software GL draws), `dbg` prints the attack and the combo.
- Fishing (2026-11-29, Claude; Eddie: "a fishing mini game ... a bit stardew valley without copying it", "Inertia arc is the way to go"):
  - A fishing rod (items.toml `fishing_rod`, tool = "fishing_rod"; in the starter kits and village stores; a 6-foot rod model, tools/gen_held_models.py). Hold use (right click / RT) to wind up, let go to cast: the bobber flies on an arc, lands and floats (lands on ground: "it needs to land in water"). Little nibbles twitch it with a soft plop; a bite is a hard dip with a splash, particles and a rumble. Use within a second hooks it; use while nothing bites reels in.
  - The reel window (ui/FishingView.h): a round pool with the fish swimming in it; the left stick (or mouse, or WASD) steers a lit arc round the rim that follows with weight (the inertia arc from the prototype); holding use while the fish is in the arc fills the catch bar, off it drains it, letting go drains it slowly. Full: caught (a card with its name, size and rarity; it goes in your bag). Empty: it got away. Fish tire as the bar fills; big ones fill slower.
  - `data/registry/fish.toml`: 17 fish and 3 kinds of junk by water (sea, lake, river, swamp, spring, the sky world's pools) and time of day (moonfish, catfish and eels at night), with how each fights (speed, darts, pauses, arc, fill, drain, pull). The water is told from the island's biome, else from sea level and how much of the surface round the bobber is water. Fish are raw food.
  - Settings > Game: Fishing (Normal / Relaxed: bites hook themselves, a wider arc, a faster bar, no drain when you let go), Fishing reel (Arc / Eighths).
  - The body plays UAL2's fishing clips: an activity clip carried on the body (`Human::activityClip`, character/HumanAnim.h; CharacterAnimator blends it in), so drawing and hits agree. The line sags from the rod's tip while it waits and pulls taut while reeling.
  - Single player only for now (on a server the catch needs the server: "fishing isn't on servers yet").
  - `game/Fishing.h` (the table, `Reel`, `Rod`), main.cpp `fishingFrame`; tests/fishing_test.cpp (new target: re-run CMake configure). `FISH_RATES=1 fishing_test` prints how often each fish is landed with perfect aim, for tuning fish.toml.
  - Script commands for testing: `fishspot` (stand by the nearest water), `fishnow` (a bite now); the pretend controller takes a left stick (`L:x,y`); `hold` brings an item from the bag to hand.
- Animation packs (2026-11-29, Claude): Quaternius's Universal Animation Library 1 and 2 Source versions (CC0, bought by Eddie) converted into `data/animations/ual1` and `ual2`: 120 + 133 clips, 168 of them new (8-way jog and walk, dodges, hit reactions by where, sword draw and sheathe, the split sword combos Light / Heavy A-D with recoveries, the uppercut, aerial attacks, ground pound, juggled reactions, kip-up, bow, fishing, mining, farming, climbing, wall runs). Same skeleton, no retarget changes. Not mapped to game states yet except the fishing clips (combos next).
- Village adjustments (2026-11-28, Claude; Eddie: "continue with the village adjustments"):
  - Farmland matched to the village: about 4 plots per home plus 8 (`farmPlotsPerHome`, `farmSpare`), farms nearest the square first, at most 4 x 4 cells (`farmMax`); the rest of the spare ground stays meadow and yard. The test 6 x 6 village went from 24 farms (457 plots, its storehouse piling up 245 carrots in two days) to 4 farms (44 plots) for its 10 homes.
  - The brown scraps on village grass: a culled tree's root flare showing at the ground (now filled back with grass and dirt: StructureManager::clearTrees) and forest leaf litter (the village's smoothing turns it back to grass: `SmoothOptions::retop`).
  - `clearTrees` also takes out bushes, fallen logs and stones (the generator's large decor) where they're wanted gone; the village line reports how many (island worlds don't put them in village sites, so usually none there).
- Farms, food and a village that runs itself (2026-11-28, Claude; Eddie: "The build hammer will designate a fenced area with interactive farm plots. Interact to plant seeds in a plot. This should not be done per voxel ... plots should need to be watered every day ... Farmers should be able to water underwatered plots and harvest finished products and restart the next plant", "seeds should only come from villages", "We also need bakeries for bread and pies and an inn that serves other foods", "I just want the villagers to self organize for now like a factory"):
  - **Farms** (`plan::Farm` in game/BuildPlan.h; the hammer's Build tab: **Farm**, drag a rectangle; console `farm [w] [d] [crop]`): a fenced area on levelled ground, its gate on the side facing you; each 3 ft cell is a plot (7 x 7 farmland, a dirt path round it). A farm is a plan of its own (the Remove tool takes it away; farms don't overlap).
  - **Crops** (data/registry/crops.toml, game/Crops.h): wheat (4 days), carrots (3), potatoes (5), cabbages (4), berry bushes (6), each with its seed, produce, yield, seeds back, spacing and four stage blocks (sprite stacks that grow taller). Pictures and blocks from tools/gen_crop_textures.py (every pack; ids 149-169), plus wet farmland.
  - **Plots** (world/Farms.h `FarmStore`, farms.dat): interact with seeds in hand plants a plot; with the watering can waters it (once a day; 8 plots a fill; fill at water or a well); on a ripe plot harvests the produce and some seeds; otherwise it tells you how the plot is doing. A crop grows one day for each day its plot was watered (counted at midnight); a dry day it waits. Wet soil is drawn dark and dries each morning. Crop edits are kept out of the plan's hand edits.
  - **The day counter**: DayClock::day, saved in time.txt; console `farmday [n]` waters every plot and passes days (for trying crops).
  - **Food** (items.toml `food = { heal, time, buff, amount, buff_time }`): right click with food in hand eats one: health back over time (new status `regen`), some with a buff (new status `vigor`: stamina back faster; or haste). Bread, berry pie (vigor), baked potato, vegetable stew (regen), carrot soup (haste), carrots, cabbages, berries; flour and wheat as ingredients. The watering can, seeds and some food are in the Test Play kit; in Survival seeds come only from villages.
  - Server: requests `farm` and `eat` (WorldRequest::Op::Farm / Eat, checked in ServerHost::allowed; protocol 12).
  - **Villages** (`village2`): farms on the spare plots and the road plots left without a home (the biggest rectangle of whole cells, 2 x 2 to 6 x 6, gate towards the road), planted and partly grown; a **storehouse** (the storage blueprint, near the square) stocked with every crop's seeds, watering cans and some produce; a **bakery** (new home kind `bakery`: the smith's layout with a new **oven** station, structures.toml) with a chest by the oven; the **inn**: the tavern hall, or in a village without one a townhouse with a chest.
  - **The village's day** (world/VillageEconomy.h, data/registry/village_economy.toml, economy.dat; console `economy`): each morning its farms are tended (ripe plots harvested into the storehouse, empty ones replanted from its seeds, all watered), the baker mills flour and bakes bread and pies, the innkeeper cooks stew, soup and baked potatoes (ingredients from the storehouse, goods into their own chests, up to a daily most and a keep), and each home eats. All in the chests, so a player sees the shelves. Nobody walks it yet: villagers acting it out comes with villagers in road villages.
  - Tests: `farm_test` (new: crops, a farm and its gate, planting, watering, growing and waiting, harvesting, drawing, saving, removing, food), `village2_test` (farms, the storehouse's seeds, bakery and inn chests, a week of the village's work).
- Road villages: plots between the roads, trees culled, ground smoothed (2026-11-28, Claude; Eddie: "I think the recursive split may be the best approach, but first we need to cull trees placed in the village area. We may also want a terrain smoothing pass"):
  - `village2` now plans everything before it touches the world, then: culls trees, smooths the ground, lays roads, levels pads, builds.
  - Plots (game/RoadPlots.h `makePlots`): the lab's recursive split in C++. Lots are cut in road coordinates (how far along the nearest road, how far back from it): across the road when a piece is long beside it, along it for a back lot, a piece by two roads first goes to each road's side. Defaults: lots about 90 voxels (30 ft) square, 100 back from a road, never narrower than 54 on the road; `diagonal` tilts that share of the cuts across a road 30-45 degrees; `fillBlocks` also cuts up blocks the roads close in. Landmark cells and the square are left for their own buildings.
  - Each plot on a road gets a generated home, the biggest of its drawn kind that fits inside the plot (then a single villager's), front to the road, as near it as it fits; plots where none fits stay as yards.
  - Trees (StructureManager `clearTrees`): world trees are only in the seed until chopped, so the old clearing found none ("0 trees cleared"). It now asks the generator for every tree in the area and takes out the ones wanted gone: their voxels only where the world still holds them (a player's build stays), not below the base, never to grow back; counted only if really there. A village clears roads and verges, the square and every building with a ring round it, keeps a third of the trees in yards and spare ground (`yardTrees`), and leaves the wood beyond.
  - Smoothing (world/TerrainOps.h `smoothArea`): each column eases towards the average ground around it (two box blurs of `radius`), by at most `maxChange`, fading out over `ease` at the box's edge. It reads earth and stone only (trunks and floors aren't the ground's height), and leaves water and its shore, buildings, trunk columns and anything a caller weights to 0 (the village: round each tree that stays). Village defaults: radius 10, at most 6 voxels.
  - House pads now slope back to the ground over 8 voxels (was 6).
  - Console: `cleartrees [radius]`, `smooth [radius] [most change] [blur]`, and `village2 ... [diagonal cuts 0-100] [fill blocks 0/1]`; the village2 line reports plots, trees kept and columns smoothed.
  - Tests (`village2_test`): real trees stamped into the test world (a flat generator with trees): none left on a road or in a home, the kept ones still standing; plots (none on a road, nearly all facing one, diagonal cuts, filled blocks); smoothing (a bump comes down by at most the limit, a wide patch's middle stays, its edge softens, nothing outside the box moves, flat ground doesn't change).
- Road villages: wider, edged roads from the palette; door paths fixed; frames over crossing walls (2026-11-28, Claude; Eddie: "paths to the houses don't exactly place correctly. I may want the main path blocks to be a wider more defined road. Generation settings for road types or perhaps a setting in the block in the pallet for that may be good", "walls placed ontop of window frames seem to cut off part of the frame. Window and doorframes should not get overwritten like that"):
  - Palettes have two new roles, `road` and `curb` (game/PieceSpec.h `pieceRoles`, choices in data/registry/palettes.toml); each curated palette has both (e.g. tudor: gravel with cobblestone edges, brick_townhouse: cobblestone with stone brick edges, desert_sandstone: cream sandstone with red). They show in the palette editor like the other roles.
  - `village2`'s main roads are now 13 voxels wide (was 9) with a row of curb stones along each edge, in the village palette's road / curb blocks (`roadvillage::Options` `roadWidth`, `curb`, `roadBlock` / `curbBlock` as the fallback). Console: `village2 [seed] [size] [palette|-] [extra] [road width 5-21] [curb 0/1]`.
  - Door paths: the path's ground was looked for from y 400 down 192 voxels, so on ordinary ground it found nothing and the path came out wrong. It's now looked for from just over the door and the road. Paths are in the road block too (3 wide, `pathWidth`).
  - Frames: where a wall crosses or ends on an opening's frame (game/BuildPlan.h `voxels()`), the frame now shows whole; before, the crossing wall's voxels cut the side post away. The hole still doesn't cut through the crossing wall.
  - Tests: `village2_test` (the road is its palette's block, its edge is curb stones, each path starts at its door's step), `plan_test` ("a frame where a wall meets it").
  - The Village Road Lab artifact has a plots pass to compare ways of filling the land between the main roads: recursive splitting in road coordinates (cuts across the road give lots side by side, each with frontage; along it a back lot), with optional diagonal cuts, against Lloyd relaxation, plus houses fitted facing the road. Not in game yet: Eddie to pick.
- A second kind of village: road villages (2026-11-27, Claude; Eddie: "Go ahead and try building a new village type with these structures and the road we discussed. Let's not depreciate the old kind in code yet."). The old kind (`village`, game/Village.h) is untouched.
  - `src/game/RoadVillage.h` (headless; the Village Road Lab in C++): a grid of cells, one chunk (128 voxels) each, on the world's chunk grid. Each cell's height is its ground averaged, plus finer heights every 8 voxels for painting.
  - Landmarks first: the square (flattest near the middle), church (high ground by the square), tavern (by the square), smithy (towards a gate), fishery and mill (by water, the mill off by default), gates on the edges. Only where a road could reach them from the square within the max climb (40 voxels between joined cells, x 1.41 diagonally).
  - Road tiles: a cell's road is the set of its 8 directions it goes. Allowed: straight (diagonals too), 45 and 90 degree bends, T, crossroads (45 degree branches as an option); the square is a plaza (any ways at least 90 degrees apart); dead ends only at a landmark's door or a gate. Every cell checks all 8 neighbours, no two diagonals cross at a corner, and joined cells keep within the climb.
  - Trunk paths, then a collapse: each landmark and gate is joined by a path search over those rules (climbing and turns cost, 90 degrees most), cheapest first; then a wave function collapse adds extra roads off the trunk (weighted by the extra setting, 25% by default). Loops that touch no landmark are pruned.
  - Painting: each link between two cells finds its own line over the ground inside those cells (fine A*, gentle grades cheap, a pull toward the straight line), smoothed (Chaikin). The level along it is the ground averaged, pinned where roads meet to the cell's height, its grade kept to 1 in 3 by each step's real length.
  - `src/world/RoadVillageBuild.h`: lays the painted roads (every column within half the road's width of a line at that line's level, gravel on top, a sloped verge). Each dry cell along a road gets a building facing the nearest road, as close as it can sit while staying clear of the road and verge and inside its cell, on its levelled ground with any trees cleared: a generated home (family, single or townhouse), or a landmark's own (church, tavern hall and fishery store from the blueprints, the smithy a generated smith's home). Then the plaza blueprint on the square with a well, a gravel path from each home's front door out to the road, and lanterns along the roads.
  - Console: `village2 [seed] [size 4-12] [palette] [extra 0-100]` builds one round you (6 x 6 chunks by default).
  - Tests: `village2_test` (on made-up hills with a lake, ten seeds: tiles reciprocate, no crossing diagonals, every join within the climb, dead ends only at doors/gates/the square, the square a plaza, every landmark joined or reported, painted roads within their grade and starting in a cell's middle; flat ground: the trunk alone, every landmark joined; built in a small world: roads laid in gravel, homes and landmark buildings up, homes are plans, none on a road, door paths).
  - Not yet: villagers (the old village's populate() reads blueprint lots; homes from plans need their own); alleys (a later pass at a finer grid); more than one home per cell; bridges.
- Generated villager homes, as build plans (2026-11-27, Claude; Eddie: "We may want new villager homes built from our new build tool first", "go ahead with the game version. we may need to connect the roof tiles together too"; worked out first in the browser, the Home Plan Lab):
  - `src/game/HomeGen.h` (headless): a home on the hammer's 3 ft grid. The footprint comes from a small grammar (a rectangle, an L or a T with a wing on the back, the smith's workshop wing on a side), sized by household and lot. The household's rooms (each a share of the floor) are split into each part like a treemap: two groups of about equal area, a cut across the longer side in that ratio, no room under 2 squares, the main room's group kept to the street. Halls are 2 squares (a door is 9 voxels); a townhouse's holds the stair against the outside wall, climbing to the street, the landing over it.
  - Doors: the front door into the hall or main room on the street; every other room a door to a room it may open from, on the middle of a shared wall at least 2 squares long. A bedroom opens off the main room, hall or landing; only when there's no other way off the kitchen or another bedroom, which costs in the score. A room with no way in rules the layout out. Windows on outside walls by room type, never beside a door, spread out (optionally mirrored about the front door).
  - Furniture: a bed in each bedroom (3 squares long, head to a wall, clear of doors, as far from the door as it fits), a hearth in the kitchen and a forge in the workshop (2 x 2 squares against an outside wall).
  - Scoring: room areas off target, long thin rooms, doors, rooms with no window, a kitchen away from the main room, bedrooms with no bed, bedrooms reached through other rooms. 40 candidates, the lowest wins. `turned()` turns a home a quarter at a time.
  - `toPlan()`: a foundation per part, a wall for every straight run of room edges on each level, the doors (9 wide, 24 high; the workshop's 13) and windows (5 by 12 on a 9 sill) as its openings, the upper deck, the stair (6 wide in its square), and a gable over each part. With a wing, the main ridge runs along the side it joins and the wing's roof runs across it on into the main roof, to its ridge.
  - `src/world/HomeBuild.h`: `build()` puts the plan in (`PlanManager::addPlan`, new: a whole plan in one undo step, the ground cleared up to its top), then `furnish()` places the bed, hearth and forge structures, turned to their wall. They're the plan's hand edits, so they stay through its rebuilds.
  - Console: `home [single|family|smith|town] [seed] [small|medium|large] [palette]` builds the best layout ahead of you, its street side facing you, on the middle height of the ground under it, in a curated palette picked by the seed. The hammer edits it like anything else; undo takes it away.
  - Roofs that overlap now join: in a plan's voxels a roof column under a higher roof of the same plan isn't made, and the smooth roof meshes cut each slope away under the plan's higher roofs (still in convex pieces), so an L's or T's roofs meet in valleys instead of one poking through the other. This applies to hammer-built roofs too.
  - Tests: `home_test` (every kind, lot and seed 1-12 gives a home; rooms fill each floor; none under 2 squares; every room has a way in; doors are 2 squares of shared wall; windows only in outside walls; 215 of 216 bedrooms have a bed; townhouses have two floors and a stair; turning; the plan's openings, deck, stair inside its squares, openings clear of wall ends, the L's roofs; built in a world: voxels, door pieces, furniture on the floor, kept through a rebuild, undone; overlapping roofs: only the higher one shows).
  - Not yet: villages don't use these yet (the next step: put them on the road lab's lots); stairs are straight only; beds are the plain bed piece.
- The sky world's far view, smooth: surface nets (2026-11-27, Claude; Eddie: "the lowest resolution chunks in the background of the floating islands look really bad. Maybe we need to do surface nets now and use those to sample the low poly background chunks"):
  - The far view's coarse cells (8 voxels; merged 16 / 32 / 64 further out) were drawn as cubes, so distant islands and the rim mountains were stacks of huge steps. Now each region's cells are skinned with surface nets (`src/world/SurfaceNets.h`, headless): a merged cell's density is how much of it is solid (0.5 to 1, 0 if empty; iso 0.4, so a cell with anything in it still shows and small islands stay lumps), one vertex per cube the surface crosses, a quad per solid/open edge, normals from the density's slope.
  - Regions read one cell past their edges from the neighbouring chunks, and a quad belongs to the region whose cell made it, so the seams between regions meet (at the same level of detail).
  - Colours: each vertex takes its highest solid cell's colour (grass on top, as before); glowing cells still glow. The far shader's face shading now blends by the normal (tops 1.0, sides 0.7-0.8, undersides 0.55) instead of stepping.
  - Settings > Sky far shape: Smooth (default) / Blocky (the old cubes); `sky_far_shape` in settings.toml. Tops only still works (just the quads facing up).
  - Not yet: where two levels of detail meet there can be a thin crack against the sky (the coarser region's skin sits a little differently).
  - Script command `camat x y z` / `camat off`: the camera held anywhere (screenshots from the air).
  - Tests: `sky_test` (a ball comes out closed, round, wound counter-clockwise from outside with normals out; two grids split by owner make the same skin; tops only; a lone cell is a small closed lump; the top takes the top cells' colour).
- The grapple: equipped like a spellbook, and aim assist (2026-11-26, Claude; Eddie: "Grapple Hook should be an item put in the equipped slot like a spell book. Not used with G. … it's very hard to hit the grapple target. Instead, maybe one near the players field of view and in range should be highlighted and the grapple auto grab it"):
  - No more G / pad RB. The Grappling Hook goes in the combat kit like a spellbook: an X / Y / B ability slot (in combat), a quick option (Start held / Left Alt + 1-8, in combat or out) or a loadout's off hand (LT). That button throws it; held, it swings. The first hook you carry goes in B by itself, once (older saves too; take it out and it stays out: `kit.hooked` in player.dat). Out of combat (and in Test Play, which has no kit) it's also used from the hotbar: hold it and click (pad: use); combat stance is the main way. The inventory calls it "Grapple - ability slots, quick options or off hand".
  - Aim assist: while a hook is ready, the grapple point or enemy nearest the middle of the view, within 28 degrees and in reach of your hand, with a clear line, is outlined, and the button grabs that one; no need to put the crosshair on it. Nearer ones get a little preference, and the one marked keeps it unless another is clearly better (no flicker between two). The prompt names the button it's in.
  - Grapple points are found from the chunk sections' runs a few times a second (`grapple::scanPoints`, `PointCache`; only runs of a grapple block are walked), not along the crosshair's ray, so a point off to the side or above you is found too.
  - Code: `grapple::Aim` / `aim` (the old `aim(world, eye, dir, range)` still works for tests), `CombatKit::fitsAbility / fitsOff / grappleReady / placeGrapple / has`, `ChunkSection::runs / rawConst`; the `grapple` input action is gone (keyboard.toml, pad.toml, the Controls screen).
  - Tests: `grapple_test` (a point 21 degrees off the crosshair caught, the nearer to the view wins, the marked one kept half way between two, out of the hand's reach and behind you not, an expanded section scanned, the cache seeing a new point; the hook fits the ability, quick and off-hand slots, goes in B once, B only in combat, a quick option out of combat, LT from the off hand, not put back after loading).
- Build mode: railings of their own, L / U / spiral stairs, walls down in the build camera (2026-11-25, Claude; Eddie: "Get it done", the next batch after storeys):
  - Automatic railings: every plan puts a baluster railing (3 ft 4 in, posts at ends and corners, a gap between balusters) round each stairwell on an upper floor, open off the stair's top step, and along a deck's open edges (a balcony past the walls), never where a wall stands. "Auto railings" on / off in the Stair and Fence settings (every plan; one undo step). Generated from the plan, so they follow the stair and the floors as they change (`Plan::rails`, `Plan::railColumns`, `PlanManager::setRails` / `setRailsAll` / `railsDefault`, `BuildTool::planRails`). plans.dat: an `R 0` line where it's off.
  - Stair shapes (Stair settings: straight, L, U, spiral): L is a flight, a square landing and a flight turned a quarter; U a flight, a landing across both, and a flight back beside the first; spiral a full turn round a post, its radius the width setting. L / U / spiral turn left or right (the menu, or T while placing). Every step stays at most 4 up (a landing is a step of its own; a spiral has at least 8). The stairwell, handrails (fences over steps), railings and Remove all work from the same step lookup (`plan::StairShape`, `Stair::count / top / stepAt / box / exitDir / toPlan`). Older stairs read as straight.
  - Walls down: in the build camera, C (or "Build camera view" in the Build tab) cycles everything / walls up (the levels over the one you build on hidden) / walls down (everything on your level cut 1 ft over its floor), per building within 300 voxels. The chunks are meshed with those boxes as air (`MeshCut`, `MeshInput::cuts`, `ChunkMesher::applyCuts`, `WorldStreamer::setCuts`, only the sections touched remeshed) and smooth roofs over the cut aren't drawn (`RoofRenderer::cuts`). Walls up also cuts the roof's eaves hanging past the walls (and the walls' top 2 voxels, where the roof's slab sits). On the ground floor in a cutaway the tools aim at the floor under what's cut away (a click through a roof lands inside), as upper levels already did (`BuildTool::planCutActive`). Nothing in the world changes; leaving the build camera puts it back. New key: `build_view` (C).
  - plans.dat is version 3: plans from older saves get their railings the next time they're changed; `planrefresh` (script / console) writes every plan out whole again (`PlanManager::refreshAll`).
  - Fix: smooth roofs on upper levels were drawn at the ground floor's height (`buildPlanRoof` used `floorY` instead of the roof level's `levelY`).
  - Script commands: `buildtool stair <straight|L|U|spiral> [left|right]`, `buildview <0|1|2>`, `buildrails <0|1>`, `planrefresh`.
  - Not yet: the cut wall tops are dark (their light is from inside the solid wall), stairs are cut down with everything else in walls down (only their footprint shows), lighting inside still has the walls' shade, pieces placed with the old Piece tab aren't cut by level.
  - Tests: `plan_test` (railing round the stairwell with balusters and gaps, beside the top step, open off it, none along walls, off and on, a balcony's open edge; L, U and spiral steps, turning either way, their bounds; a U stair's top step a storey up beside its foot; shapes kept through saving).
- Build mode: storeys, stairs, fences and railings (2026-11-25, Claude; Eddie: "We also need stair modules and second+ floor support", "We should be able to adjust wall height per level", "fence/railing tools … a single block wide … gaps between them like a real fence"; ROADMAP "Build mode" step 9):
  - Levels: Page Up / Page Down (or the Level row in the Build tab) choose the storey the tools build on (ground floor and 5 above). Upstairs the cursor sits on that level's floor over the building (the aim's ray crosses it, through the walls below), so walls and rooms are drawn where they'll stand. A room drawn upstairs gets its floor (a deck, 2 voxels thick, on the walls below); Foundation upstairs lays a floor; walls, pillars, frames and roofs all belong to their level (a roof sits on its level's walls).
  - Wall height per level: each level has its own wall height (`Plan::levelH`); a wall follows its level's unless it has its own. The Height tool on a wall changes its whole level (every level above moves up or down with it, nothing torn down); with Sprint held, only that wall.
  - Stair tool: drag the way it climbs (or click: the way you look): a straight stair from the level's floor to the next, steps 4 up and 4 along (45°, under what a body climbs without jumping), its width in the menu. The floor above is cut away over it (the stairwell); it changes length with the level's height. Remove takes it out and the floor closes again.
  - Fence tool: drag a fence or railing one voxel wide at any angle: picket (pickets with a gap between each, two rails, posts every 8), rail (posts every 6, two rails, open between), panel (solid boards between posts) and baluster (a top rail on balusters with gaps: stairs and balconies); height in the menu. Over a stair it follows the steps (a handrail). Garden fences off any building get their own plan on the ground. Blocks: the palette's beam and posts.
  - Code: `plan::Deck`, `plan::Stair`, `plan::Fence` / `FenceStyle`, `Plan::levelH / levelHeight / levelBase / levelY / heightOf / stairwell / footAt`, levels on `Wall`, `Pillar`, `Roof`; `rooms(plan, level)`; `PlanManager::setLevelHeight`, `addDeck`, `addStair`, `addFence`, `planUpstairs`, the add functions take a level; `PlanTool::Stair / Fence`, `BuildTool::planLevel / planStairW / planFenceStyle / planFenceH`. plans.dat keeps reading older files (walls without a level are on the ground floor).
  - Script commands: `buildlevel <n>`, `buildtool stair`, `buildtool fence <style>`.
  - Not yet (done since, entry above): L- and U-shaped stairs, spiral stairs, railings by themselves, walls-down per level.
  - Tests: `plan_test` (a room upstairs on its deck, its walls painted inside, a stair's first and last steps and its stairwell, a railing on the steps, the ground floor's walls raised carrying the floor above, picket and rail fences with their gaps, removing a stair and undo).
- Build mode: roofs, door styles, a tidier Build tab (2026-11-25, Claude; Eddie: "proceed with other build hammer improvements like the roof"; ROADMAP "Build mode" step 8):
  - Roof tool: click in a room for a roof over its walls (the room found by flood fill; outside any room, over all the plan's walls), or drag a rectangle. Styles gable, hip, shed and flat; peak (how far the ridge rises over the eaves) and overhang set in the menu. On a roof: click to give it the menu's style, peak and overhang; T turns the ridge (a shed: which way it rises). Height on a roof: peak up / down 3. Paint on a roof: its block (the palette's roof, or any block in the list, now with thatch and roof tiles). Remove takes a roof before what's under it.
  - The roof's eaves sit on the walls along its edges (the tallest of them); a gable roof carries its end walls up into gables (their faces like the wall's), and a frame can go up into a gable. Voxels: a slab per column thick enough to close the steps (`plan::Roof`, `Roof::facets` / `rise`, `Plan::wallTop`, `roofBase`); with Settings > Roofs: Smooth the roof renderer draws each slope as a plane cut where it meets the others (ridge, hips), with fascia and barge boards round the edge (`RoofRenderer::rebuildPlans` / `buildPlanRoof`, redrawn when `PlanManager::revision()` changes; freshly made roofs relight quickly so they aren't dark while the world's light is baked again).
  - Door frames: choose the door piece in the menu (plank, ledged, framed, dark), kept per frame (`Opening::door`; `BuildTool::planDoor`).
  - The Build tab: the tools in two rows with the help for the one pointed at, the sizes shown for the tool chosen (frames, roofs, or walls and pillars), so it fits the screen.
  - Script commands: `buildtool roof <gable|hip|shed|flat>`, `buildtool frame <open|door|window>`, `buildmenu`.
  - Not yet: round towers' cone roofs, roofs on angled walls (a roof is a rectangle on the grid's lines), dormers, a roof's own eave height in the menu (it follows the walls).
  - Tests: `plan_test` (a gable over the house: ridge, eaves on the walls, overhang, gables, no gaps; peak raised; hip; shed; the roof rising with the floor; removed with its gables; undo; a click in a room).
- Build mode: pillars, snapping, frames, doors and windows (2026-11-25, Claude; Eddie: "Keep going"; ROADMAP "Build mode" steps 4 and 7):
  - Pillar tool: click to stand a pillar (square or round, 1-15 voxels across, set in the menu) on the grid or a part; it takes the place of any wall there and is as tall as the tallest wall it's in. Pillars at a room's corners hide the joins.
  - Snapping: Room, Wall and Pillar snap to parts first (wall ends and middles, pillars, foundation corners, old build pieces' corners within 40 voxels), then the 3 ft grid; hold Sprint for any voxel. The cursor shows what it caught (cyan a part, yellow the grid, white free). A wall from an off-grid point keeps to straight, 45° and 2-to-1 by the voxel.
  - Frame tool: click a wall to cut a frame where you aim, filled with a door, a window or nothing (the menu sets which, and its width, height and height off the floor; door 10 x 24, window 9 x 12 at 9 up). A frame of the palette's beam goes round it; a window gets the palette's glass in the wall's middle (none if the palette has no glass). A door is a real door piece (opens and closes, NPCs use it) the plan places, moves with the floor and removes with the frame; only on straight walls (an angled wall's door frame stays open). A frame over another replaces it; Remove takes a frame out before its wall. Frames are kept through height and floor changes and saved in plans.dat.
  - Code: `plan::Pillar`, `plan::Opening` / `plan::Fill` (game/BuildPlan.h); `PlanManager::addPillar`, `snap`, `addOpening`, `setOpeningFill`, the door pieces (`doorsWanted`, `dropDoors`, `placeDoors`; their edits aren't kept as hand edits); `PlanTool::Pillar` / `Frame`, `PlayerInteraction::planKeys`, the Build tab's frame settings.
  - Tests: `plan_test` (pillars, snaps, door and window frames, the door rising with the floor, removing a frame, undo, an angled wall's door frame).
- Build mode, first steps: buildings as plans (2026-11-25, Claude; Eddie: "retool the build hammer … replicate many functions from the sims 4"; ROADMAP "Build mode"):
  - A new "Build" tab in the hammer's menu (the other tabs untouched): tools Foundation (drag a rectangle of 3 ft cells), Room (drag a rectangle: four walls), Wall (drag from a grid point: straight, 45° or 2-to-1, the "22.5°"), Paint (click a wall's side), Height (click a wall: 1 ft taller, crouch: lower; a foundation: its floor up or down), Remove; sizes for new ones (foundation height, wall height, thickness: 3 by default), the paint block (the palette's, or any wall or inside block). Z undoes the Build tab's changes. In Survival it's free for now.
  - Buildings are kept as plans (`game/BuildPlan.h`, `world/PlanManager.h`, saved as `plans.dat`): foundations and walls on the world's 3 ft grid, the voxels made from them. Rooms are found by flood fill: a wall's face toward the outside takes the palette's wall block, its face toward a room the inside paint (a wall between two rooms: two insides), its core the wall block; the foundation's top inside a room is the floor. Each side of each wall can be painted. A foundation laid against another joins its plan; a new one clears the ground above its floor.
  - Changing a wall's height or the floor's rewrites only the voxels that change; everything done by hand inside a plan (a block broken out of a wall, a torch on the floor) is kept as an override in the building's own frame and laid back each time, so it rises with the floor (`WorldEditor::onEdit`, label "plan").
  - The build camera (B with the hammer in the Build tab): over the ground looking down at a point, WASD moves it, the wheel zooms, the mouse turns it; the body stays put. The grid shows round the cursor, drags show the foundation's outline or the walls.
  - Script commands for testing: `hold <item>`, `buildtool <tool>`, `buildcam x z dist` (with VOXELRPG_FAKE_PAD for the button).
  - Not yet: pillars, snapping to parts, curves and circles, smooth angled walls, frames, doors and windows in them, roofs, more storeys, walls-down in the build camera, a pad button for the build camera, plans on a server (the tab says so).
  - Tests: `plan_test` (foundations, rooms and their faces, the palette's blocks, a wall raised writing only its new voxels, hand edits kept through a wall and a floor change, painting, 45° walls, the snaps, remove and undo, saving).
- Spell groundwork (2026-11-25, Claude; Eddie: "Do the spell groundwork"; ROADMAP "Then: spell groundwork" and "Spells"):
  - Spells are data: `data/registry/spells.toml` (`game/Spells.h`, `gSpells`). A spell is a delivery (self, touch, cone, projectile, beam, area, wall, rune, summon), a use (tap, cast, charge, channel, toggle), `when` (ground, air, sprinting, grappling, rolling), hands, a cast pose (`anim`), tags, targets, a shape (range, radius, width, arc, duration, every, speed, gravity, homing, count/spread, bounces, pierce, assist), a list of effects (damage with a type against resistances, push / pull, poise, status: burn, slow, freeze, poison, silence, haste; heal, ward, place a structure, blink, light), triggers (`on_hit`, `on_expire` cast another spell where it happened: spells chain), a look (colour, particles) and a cost (stamina for now, cooldown, drain). New spells need no code.
  - The effects and deliveries are C++ written once: `sim/SpellSystem.h` (bolts, beams, areas, wall strips, runes, auras, channels, statuses, wards, cooldowns, summons), run by the Simulation (deterministic: a server runs them). Each spell gets its own cast attack (`AttackDef` id `spell:<id>`, with `spell`, `cooldown`, `when`, `channel`), so it plays like any attack: stamina, the wind-up, a charge held (`AttackState::power`), a channel held at its moment (`channelled`). The button held is `HumanIntent::castHeld` (sent over the network). Damage now goes through `Human::takeDamage` (a ward soaks it first).
  - 17 spells, one example of every delivery and use, each with a spellbook (items.toml `spell = "<id>"`; in the player kit for testing; new held books for fire, shock, arcane, nature): Windburst and Ice Spike (moved over, same behaviour), Firebolt (tap; burns, bursts into embers: a chain), Spark Fan (charge; three bolts, bounce), Shocking Grasp (touch), Arcane Beam (channel), Blink, Mending Light (ground only), Bark Skin (ward, cooldown), Frost Nova (charge, round you, freezes), Frost Rune (a trap that bursts into Frost Burst), Spore Cloud (an area that poisons and slows), Stone Wall (a wall structure, `spell_stone_wall`, gone after 12 s), Call the Mushnubs (two summoned Mushnubs fight for you 30 s), Ember Aura (toggle).
  - Cast poses: `anim_map.toml [casts]` maps push, overhead, slam, self, throw, channel, sweep, place to clips (a spell's attack is found by its pose, `AnimMap::attackKey`), so new clips never touch the spells.
  - NPCs use the same spells: `casts = [{ spell, range, every }]` in npcs.toml (npc/States.h `castSpell`), a monster swing can cast one (`spell` on a swing), `resist = { fire = 0.5 }`. The Mushroom King throws a Spore Cloud at you from afar with his Wave clip (`clips.cast`). Summons take their summoner's side (`Npc::summoner`, Simulation hostile / friendly).
  - Grapple and spells: a spell whose `when` includes grappling is cast mid-pull (Firebolt, Blink); others wait for the arrival.
  - Looks: particles per school and stage (particles.toml `spell_<school>_cast / _trail / _hit / _tick`), bolts in their colour with a trail, beams, rings for areas, runes and auras (main.cpp). Console: `cast <spell> [power]`, `spells [tag]`.
  - Not yet: mana (stamina for now), staves, enchanted weapons, the skill tree (slots still hold books), sounds for spells, real light from spells, other players seeing your spells on a server (the effects happen there; the bolts aren't sent), textured particles (a Kenney Particle Pack would help).
  - Tests: `magic_test` (every delivery and use, chains, statuses, wards, resistances, cooldowns, when, a rune set off, a wall across the way, summons on your side and gone after their time, the King casting); `spell_test` updated.
- The grapple and the Hywirl, Mushroom Islands phases 2 and 3 (2026-11-25, Claude; Eddie: "Let's do grapples. This purple guy from the quaternius asset pack should be the grapple flying monster"):
  - The Grappling Hook (`grappling_hook`, items.toml `grapple = { range, speed }`; in the player kit for testing; `give grappling_hook` on an old save). Press G (pad RB out of combat; in combat put it in an X / Y / B slot) where you look: it catches on a grapple point (blocks with the new `grapple` flag, like `grapple_point` under the bigger glowing mushrooms' caps) or an enemy. Tap: pulled all the way (90 vox/s); at a point you come up over it with a hop and your air moves back; at an enemy it's a lunge that stops in reach, and an attack or spell pressed on the way comes out as you arrive. Hold: swing on the rope (a pendulum; near the ground it pulls you up clear first; steer to pump it, crouch to climb), let go of the button to fly off with your speed, jump to let go with a hop. A stagger, being knocked down, the anchor gone or the rope stretched past its reach drops it.
  - Aiming helps a little (a few degrees round the crosshair; points and enemies only, nothing behind a wall). What it would catch is outlined (yellow a point, red an enemy) with a "G: grapple" prompt. The rope is drawn from the hand to the hook, flying out as it's thrown.
  - Where it lives: `game/Grapple.h` (constants, `grapple::aim`, `follow`), `game/GrappleState.h` (on every body), `VoxelPhysics::grappleTick / swingStep`, `Simulation::grappleOk / followGrapple` (checks every throw: carrying one, in reach, a real point, an enemy that's after you; the anchor follows its body). The throw goes over the network in the intent (target worked out on the client, checked on the server). Input action `grapple` (keyboard.toml G, pad.toml RB in [explore]). Held model `grappling_hook.vxm` (tools/gen_held_models.py).
  - The Hywirl (`hywirl`, the kit's purple Flying monster, `data/models/monsters/hywirl.vmon`): flies (`fly = { speed, fast, hover, grapple_point }` in npcs.toml; `Human::flier`, `VoxelPhysics::flierTick`: no gravity alive, collides, falls dead). It wanders at its hover height, and in a fight circles over you out of reach, dives in to headbutt or punch (its swings), and climbs away (`Combat::flyerFight`; walking brains steer it through the air with `NpcManager::flySteer`). Its grapple point under it: hold G on it to swing from it, tap to lunge and hit it in the air. Roams the bowl in the sky world only (roaming.toml `hywirls`, new group key `worlds = ["sky"]`).
  - Script commands for testing: `lookat x y z`, `grapple <frames>`.
  - Not yet: other players' ropes aren't sent (you see your own; on a server others' bodies move but no rope); the flyer doesn't feel your weight; no grapple-point blocks along the rim road yet; no sound for the throw.
  - Tests: `grapple_test` (aiming, the tap pull and hop, the swing holding its length and letting go with its speed, the lunge with its attack on arrival, no throws without a hook or at friends, the Hywirl flying, fighting, swung from and dropping the rope when it dies, the throw over the network).
- Mushroom Islands, phase 1 (2026-11-25, Claude; Eddie: "create that first bowl island as a start", ROADMAP "Mushroom Islands"):
  - Step 0, the height cap: measured with `tests/sections_bench.cpp` (the `VOXEL_SECTIONS` define in voxel/Voxel.h). At 16 sections (2048 tall) generation stayed the same (33 vs 34-39 ms a column) but the light bake went from 57 to 95 ms (+65%); memory didn't grow (empty sections cost nothing). Kept at 8 (1024 tall): the sky world's layout fits under it.
  - New World > Mushroom Islands (`WorldType::Sky`, key `sky`, also `new_world sky` on the server): `worldgen/SkyGenerator.h` builds islands from parts laid out in `data/worlds/mushroom_islands.toml` (the start island, the bowl, the village, two medium islands, the giant mushroom, the ascent and the summit; 45 small ones scattered for the view). An island's outline wanders round a circle, its top comes from its role (start, stone, brush, body, bowl), its underside hangs as rock (lichen and moss stone seen from below) with spikes. Floating columns: `TerrainColumn::floor / under / underDepth`, honoured by the base `generateChunk`.
  - The void kills: falling below `void_y` you die, and come back at your spawn point with your equipment (`VoxelPhysics::setKillY`, `Simulation::setVoidKills`).
  - Seeing it all from afar: `render/SkyFarView.h` (cells in `world/SkyCells.h`, shaders `skyfar.vert/frag`). The world as cells of 8 voxels, from the generator where no chunk has been seen and from the real voxels where one has (so edits show), meshed per 4x4 chunks at four levels by distance, glowing blocks kept bright. Saved as `skyfar.dat`. Settings > Sky far view: Off / Tops only / Full (settings.toml `[world] sky_far`). Other worlds keep the height-map far view for now.
  - Stepping stones from the start island to the bowl's pass: every jump sized from the real jump (`SkyGenerator::jumpReach`, at most 75% of what a walking jump clears).
  - The bowl: a ring of sharp mountains (about 1000 across at the road round its inner rim) round a mycelium floor, a lake near the middle, a gravel road round the inner rim, one pass facing the stones.
  - Glowing mushroom trees (3 sizes x 3 colours x 3 shapes; new blocks `glowcap_blue/pink/green`, `shroom_stem`, `mycelium`, `grapple_point` under the bigger caps for phase 2), thickest in a ring round the lake. Tiles painted by `tools/gen_sky_textures.py` in all three packs.
  - Bonfire and spawn points: the `bonfire` structure (tag `rest`) is built just inside the pass when you first come near; using it (or a bed) heals you and sets your spawn there; using a portal sets it there too (`Player::chooseSpawn`, saved in player.dat as `spawn`).
  - The Mushroom King stands at the mouth of the abandoned mine on the far side of the bowl (toward the village). The mine is a framed tunnel with lanterns through the mountains, boarded across; when he falls the boards come down (`GameSession::tickSky`, kept in `sky.dat`). The bowl's floor counts as dense forest, so Mushnubs roam it.
  - Not yet: rest and spawn points for server clients; the sky world isn't joined to the main world by a portal yet (make it from New World); no chain of stones beyond the bowl; far islands look blocky at the coarsest level; glow from far mushrooms doesn't light the ground near them.
  - Tests: `sky_test` (the layout, floating islands, every stone's jump, the bowl's sites and the mine's boards, the void killing and respawning, the far view's cells from the generator and the voxels agreeing).
- Mushroom monsters (2026-11-22, Claude; Eddie: "the mushroom characters for sure", "use his animation set", "King shouldn't get ragdolled unless he dies"):
  - Monster models: `tools/import_monster.py` turns a rigged, animated glTF (the Quaternius monster kit, CC0) into `data/models/monsters/<name>.vmon`: flat-shaded faces coloured from the kit's swatch texture, skin weights (4 bones a vertex), the skeleton and every clip at 30 fps. `character/MonsterModel.h` reads and poses one; `character/MonsterAnim.h` picks which of its own clips plays (dead, attacking, just hit, in the air, running, walking, standing) and fades between them. `CharacterRenderer::drawMonster` draws it skinned, with the characters' toon light bands and their edge lines (`Placed::mon`), so they sit with our people.
  - Mushnub and Spiny Mushnub (`mushnub`, `mushnub_evolved`, faction `fungi`): they get about like slimes (hops, a lunging bite, hurt by touch) but are drawn as their models: Walk, Jump in the air, Bite_Front lunging, HitRecieve, Death. They roam in woods and wet ground (roaming.toml group `mushnubs`).
  - Mushroom King (`mushroom_king`): 26 voxels tall, his own model and clips only. Not a person, so a hit only pushes him and he dies on his Death clip, no ragdoll. He walks up and swings (`swings` in npcs.toml, `Simulation::swingTick`): a punch, and his club (heavier, wider, can knock you down), each clip played slower than it came so the wind-up reads. A guard raised toward him blocks for stamina; a roll goes through. Boss health bar. He only comes from the console for now (`spawn mushroom_king`). His Wave, Yes and No clips are kept for spells.
  - Not yet: on a server, clients don't see the King's swing (the swing isn't sent; the hit is); no parry against swings; the King isn't placed in the world.
  - Tests: `monster_test` (the files read, idle stands on the ground, clips move it; `--png <dir>` draws them without GL), `mushroom_test` (the types, the King's fight, a guard blocking him, no ragdoll, which clip plays).
- Hit reactions, combat review part 1 (2026-11-21, Claude; Eddie: "combat still feels a bit off, probably because of ragdoll jank"):
  - Every hit that lands kicks a lean spring in the animator: the body rocks away from the push and twists with where it landed, the head a beat behind, arms flung out a little, settled in about half a second (`CharacterAnimator::reactions`; `Human::hurt`, set in game/CombatHits.h). Bigger reactions kick harder (`HURT_SIZE`, `HURT_BLOCKED`, `HURT_PARRIED` in game/Combat.h). A flinch is just this.
  - Reaction clips we already owned, set in `data/animations/anim_map.toml [reactions]` (AnimMap.h): a stumble plays `Hit_Chest` (`Hit_Head` for a hit on the head) stretched over its hitstun, less of it for a hit from behind or the side; a broken guard `Idle_Shield_Break`; a parried attacker reels through `Hit_Chest` slowly over its opening. Launched or slammed, the upper body holds the reel.
  - The ragdoll's wobble on flinches and stumbles is much smaller (`REACT_WOBBLE` per reaction: 0.12 / 0.22, was 0.33 / 0.55); launches, slams, knockdowns and deaths are still the ragdoll's.
  - Settings > Game > Hit physics: Off / Light / Full (2026-11-22, Eddie: "the ragdoll is too much"). It is how much a hit that doesn't knock the body down hands it to the ragdoll. Before, every such hit drew the body 100% from the ragdoll, with muscles cut to as little as 10% for about a second, so a stagger or a parry flopped and hid the animation. Light (the default): at most 30% of the drawn body is ragdoll, fading out in 0.45 s, and the muscles keep at least 60%. Off: the ragdoll stays out of it. Full: the old way. Knockdowns and deaths are the ragdoll's in all three (`Ragdoll::hitPhysics`, `LIGHT_SHOW / LIGHT_FADE / LIGHT_STRENGTH`; settings.toml `hit_physics`; ragdoll_test "hit physics").
  - Knocked down, the limp ragdoll's muscles reach for `Hit_Knockback`'s shape (`Death01` dying). A body that lands on its back gets up with `LayToIdle` (1.1 s; the ragdoll hands over in the first half, `Ragdoll::lyingHow / RECOVER_FACE_UP`); face down it pushes up the old way (0.8 s).
  - On a server the hit events make the bodies lean and stumble on each client too (looks only; the server doesn't send the reaction itself, so a broken poise or guard shows as a stumble).
  - Turning it down: `lean = 0` in anim_map.toml stops the spring; `use_clips = false` the clips. Tests: anim_test "hit reactions", ragdoll_test (lies on its back, which way its feet point). Script command `third 0|1` for checking in third person.
  - Fixed (2026-11-22): quitting crashed on Windows after the first quit fix (Eddie's crash-20261122-141647: a pure virtual call freeing the animation clips at exit, after ozz's allocator was gone). `gAnims` now leaves its clips to the OS at exit (AnimClips.cpp).
  - Not done (rest of the combat review): air combos, feints, an aggression budget, recorded hit sounds, sending the exact reaction over the network.
- Logs, crash reports, F2 screenshots (2026-11-21, Claude, for the friend test):
  - Everything the game prints also goes to `logs/game.txt` (the server: `logs/server.txt`), flushed line by line; the run before is kept as `game-previous.txt` / `server-previous.txt` (`src/app/Log.h`). The first line has the date and network version. Test runs of the server (`--ticks`) don't log.
  - `logs/` is committed on purpose (Eddie: "make sure logs on my machine get pushed too so agents can see them"): when Eddie pushes, agents can read his logs. Crash dumps (`logs/*.dmp`) are ignored by git (binary, big); `screenshots/` too.
  - A crash leaves `logs/crash-<date>-<time>.txt`: what happened and where, the call stack, the last 60 lines printed, the build (`src/app/CrashReport.h/.cpp`, in voxelrpg_core). On Windows also a minidump (`.dmp`, opens in Visual Studio with the build's .pdb) and a message box saying where the report is. Release builds on MSVC now make a .pdb (`/Zi`, `/DEBUG`), so the stack names functions and lines: keep the .pdb of a build you hand out. Console `crashtest now` crashes on purpose to check it.
  - F2 saves the frame (HUD included) to `screenshots/VoxelRPG-<date>-<time>.png` with a note on screen (`src/app/Screenshot.h`, a PNG writer with no library). Script `shot <file>.png` writes a PNG too (any other name: the old PPM).
  - Fixed: the game crashed on quit (the blade trails and particle renderers deleted their GL objects after the context was gone; now released in main.cpp's shutdown).
  - The friends' readme says where the logs, crash reports and screenshots are; the server readme where its log is. Rebuild with `package.bat` and put out a new release for testers to get it.
- Docs-only pass (2026-11-21, Claude, asked by Eddie after the first friend-test release; no code changed):
  - `tools/dist/README-Client.txt` (what testers read): the controller section matches today's layout (LB sprint / roll everywhere, the D-pad picks the hotbar and left hand out of combat, the hammer's buttons), what works on a server now (building, tools, chests, the gate; not yet talking, searching bodies, dev tools), things to try, a slow-computer section, known problems, and how to report one. F2 is no longer listed: it's bound but does nothing (now in ROADMAP Open issues).
  - HANDOFF.md cut from 387 to about 140 lines: rules renumbered, rule 3 says "since Eddie's last push" instead of a commit that goes stale, a rule to name who made a change; the older session notes moved word for word to `docs/project/handoff-history.md`.
  - AGENTS.md: reading order (AGENTS, then HANDOFF, ROADMAP, CHANGELOG), file sizes, the full list of shader toggles, what the UI font has now.
  - ROADMAP.md "Known gaps": water doesn't spread (rivers only look like they run), island villages are built at their sites, shadows are coarse terrain shadows only. BUILDING.txt runs every `*_test.exe` instead of a list of 15.
- Plants bend from the root (2026-11-21, Eddie: "the bottom of the sprite should be anchored and the higher up the more it is affected"): every corner of a plant's picture leans by its height above the plant's root, more than in proportion (Mesher.h sprites: pad0 bits 4-7, counting other plant blocks under a stack; shaders/chunk.vert `bend`). A flower head on its stem now leans with the stem's top instead of staying put at the joint, and tall plants' tips move most. (Settings > Plants: Windy.)
- Portal views in the far world's light (2026-11-21, Eddie: "main world is not showing right time of day from dungeon"): looking through a gate into another world, the view takes that world's time of day (sky, sun or moon, haze, the light on its voxels and bodies) and its land's sun and shade (the map of its distant terrain, kept while you're away), not the world you're standing in. Script commands `pad <buttons>` (the pretend controller, VOXELRPG_FAKE_PAD), `newworld <name> <seed>`; `dbg` shows combat, the gate in reach and its menu.
- Light from the land (2026-11-21, Eddie: "lighting normals based on time of day using our terrain map"): a coarse height map of the whole world (8 voxels a cell or more, at most 1024 a side) built from the generator on a thread of its own (`render/TerrainLight.h`, owned by the world's `FarTerrain`). Settings > Graphics, each with a plain setting:
  - Sun shading (Terrain, default): the ground's tops (and plants) near the ground the map knows, and the distant terrain, are lit by the land's smooth slope toward the sun or moon, so hillsides brighten and darken through the day.
  - Terrain shadows (On, default): per cell the height below which the light is behind a hill, from one sweep across the map toward the light (worked out again on the thread each time the light turns 0.35°). Valleys fall into shadow at dawn and dusk; the voxels, props, smooth roofs, the distant terrain and characters (their sky light) all take it. Coarse by design: hills shade, houses don't.
  - Cloud shadows (Off, default): drifting patches with the wind. There are no clouds drawn in the sky yet.
  - Shaders can `#include "file"` now (`Shader::readFile`); the shared part is `shaders/terrainlight.glsl`. Portal views of another world are lit plain. Script command `cmd <console command>`.
- Rendering optimizations, second pass (2026-11-21):
  - Hidden chunk culling (Settings > Graphics, on by default): after the world pass each section in view is tested as a box against the depth (an occlusion query, nothing drawn); one that didn't show isn't drawn until a later test says it shows again. Answers are read a frame or two late, never waited for; the section round the camera, and everything after a jump or a change of world, always draws (`OpenGLRenderer::occludedSection / queueOcclusion / runOcclusion`). Inside a house: 25 sections drawn instead of 72, 0.3 M vertices instead of 17.6 M, same picture. F3 and `dbg` show the hidden count.
  - Render scale (Settings > Graphics: Full, Auto, 85%, 70%, 50%): the 3D view drawn into an offscreen buffer at that share of the window each way and stretched over it; the HUD stays sharp. Auto times the scene on the GPU and steps the scale between 50% and full to stay inside a 60 fps frame (`OpenGLRenderer::beginScene / endScene / steer`; main.cpp's `drawWorld` wraps the scene, `drawWorldScene`).
  - The distant terrain takes each biome's plants and trees into its colour (`FarTerrain::makeLook`, from decorations.toml): grass shows its flowers and tufts as much as they cover it, forest its trees' own leaves by their shares (red oak, maples, birch; the rest the built-in oak), so it matches the voxel chunks where they begin.
  - A world nobody is in and nothing sees (single player: not through a portal) steps half as often, two ticks at a time (`Worlds::SLOW_STEPS`); its NPCs keep the same pace. Servers step every world fully.
  - Portal views draw their sections near to far too.
- Controller layout (2026-11-21, Eddie: "the layout change between modes is confusing"): LB sprints (hold) and rolls (tap) in every layout now (both); out of combat the D-pad picks what's in hand: left / right the hotbar, up the left hand (off-hand 1, 2, none: `InputAction::CycleOffhand`, `Inventory::cycleOffhand`); the shoulders and B are free there. Tools that take the pad (the hammer, dev tools): B lets go, and with Y held the D-pad moves the piece (or sizes the tool), RB / B up / down. data/controls/pad.toml and the HUD hints follow; controls_test.
- Interacting on servers and in a fight (2026-11-21):
  - On a server, {interact} at a gate opens its menu (it was skipped on servers: only searching bodies and talking stay single player for now), and on a chest it asks the server for it (it said "not yet").
  - In combat stance (or with a weapon out), {interact} (E, or Start + LB on the pad) still opens doors, chests, gates and bodies, and the aim label shows: `PlayerInteraction::interactOnly` (no breaking or placing in a fight).
  - NPCs far off (over 100 vox: every 2nd frame; over 220 or behind you: every 4th) animate less often, the time saved up so they keep pace; hurt, limp or attacking ones every frame.
- Still no flash at a gate (2026-11-21, Eddie: "a flash of the area behind the portal for about a frame"): the drawn camera lags the body (it's placed between the last two ticks), so just after a crossing it sat behind the gate you came out of, and that gate's back face showed the world you'd left. Now, with the camera on the far side of an opening from your body: coming out, nothing is drawn through it; going in (the camera ahead), the view through it fills the space past it (`portalview::TUNNEL`, main.cpp's tunnel / justOut). Single player and servers alike.
- No flash crossing a server's gate (2026-11-21, Eddie: "a flash of the previous world… it needs to be seamless"): the game crosses the moment its own simulation does, as in single player, instead of waiting for the server's word (between the two, the camera was behind the opening with nothing drawn through it). The client's copy of a world now has the server's links to cross (`GameSession::attachRemote` gives the simulation its portals); `remoteTick` takes the player's crossing and does the swap (`crossIntoWatched`, shared with the server-first case). The server, with the same inputs, crosses the same way; its Swap then arrives on the watch connection as confirmation (`pendingCross`; none in 3 s: join again where it has you). Inputs sent on the new connection before the server swaps are kept and used (a watcher's Input isn't dropped; `promote` keeps them), so there's no stop either.
- No pop-in crossing a server's gate (2026-11-21, Eddie: "brutal pop-in"): the far world is streamed whole round its gate while you're near it (full mesh distance, all workers; was 3 chunks), the world you left stays whole too, and the swap moves the camera with you at once and reads the new world's realm at once (the frame after a swap used to update the streamers from the old camera and with no links, unloading both). Each world's distant terrain and what's been seen of it are kept across crossings (`farKept`), not made again. Script `dbg` lists unmeshed chunks near you and the far streamers.
- The rest of phase 3 (2026-11-21):
  - Chests on a server: {interact} on a chest asks the server (`Msg::Container` "open"), its items come back (`Msg::ContainerState`) and the inventory screen opens with it; every rearrangement is sent ("set": the chest's items and yours) and taken only if nothing was made or lost between the two (and it isn't a showcase); otherwise the truth is sent back. Others with the same chest open see it change. Worn and held items stay put. `ServerHost::container`.
  - Parries judged at the defender's time: a hit on a player on a server whose guard isn't up waits as long as that player is behind (its view delay, at most 0.15 s); if the guard goes up meanwhile it's parried, as it was on their screen; otherwise it lands then (`Simulation::landPending`, resolveHits' defer). hit_test "parries at the defender's time".
  - The ragdoll's target comes from the simulation (`BodyPoses::update` sets it each tick), so a server's ragdolls (knockdowns, getting up) move like the clients' without a renderer.
  - Others see your axe swing (`BodyState::swingT`, `Human::puppetSwing`).
  - Protocol 11. net_test "chests".
- Seamless gates on a server (2026-11-21, servers slice 3): on a server you see the crypt through the gate (and the main world back through the crypt's), with whoever's over there, and walk through with no load. The game opens a second, body-less connection to the far world (`Hello::watch`: a watch connection; the server sends it that world round the gate, its bodies, nothing it sends is acted on) into a copy of that world (`Worlds::addRemote`, "srv:<name>"), streamed round the far end and drawn through the opening like single player's; the links come in the realm state (`link` lines, `PortalLink::viewOnly` on the client: drawn, not crossed). When the server moves your body through, the two connections swap (`Msg::Swap`: `ServerHost::demote` / `promote`; the client: `ClientWorld::becomeWatcher` / `becomePlayer`, `Worlds::transfer`, `switchFocus`); without a watch connection ready it's the old rejoin. Protocol 9. Script command `join <address> <name>`. net_test "seamless".
- Rendering optimizations, first pass (2026-11-21):
  - F3 shows the GPU's time per pass (far land, world, bodies, portals, effects, glass, HUD and menus; `render/GpuTimers.h`, timestamps read back three frames later, only while F3 is on) and the sections, vertices and skipped vertices drawn.
  - Each section's solid faces are kept by direction (`ChunkMeshData::faceStart`, in the mesher's sweep order); a direction whose faces all face away from the camera isn't drawn (`ChunkMesh::drawOpaque`, one multi-draw for the rest). Works in portal views too (their own camera).
  - World sections are drawn near to far, so hidden pixels are thrown away before shading.
  - A body is one draw (its 15 bones' matrices at once, the bone picked by vertex number: the parts are one run in bone order) instead of one per bone, in the colour and the outline passes; uniform locations looked up once (`CharacterRenderer::loc`).
  - Bodies further than 240 vox skip the outline pass (unless glowing).
- The gate on a server, from the game (2026-11-21, servers slice 2): at a server's gate, {interact} opens the same menu as single player (open a dungeon, close it); the pick goes to the server (`Msg::Gate`), which checks you're at a gate of your world and does it, telling everyone it concerns. Each world's players are told the realm as they see it (`Msg::RealmState`: their gates, the open instance, its clock; `PortalDirector::readRemote`), so the "Portal {interact}: use" hint and the instance clock on the HUD work on a server too. Closing from the main gate with nobody inside closes it at once; with someone inside it starts the closing countdown. Protocol 7. net_test "a realm server".
- A realm on the dedicated server (2026-11-20, servers slice 1): the server runs the main world and every instance its gate opens at once (`server/RealmServer.h` over `server/Worlds.h`, one `ServerHost` per world). The gate is built by the spawn and goes seamless on the server once the crypt is up; a player who walks through is moved into the crypt's simulation and their game joins again there (`Msg::Travel`, protocol 6: a short load for now). Players' files say which world they're in (`realm_world=`), so leaving inside the crypt and coming back puts you back in it; when an instance closes everyone inside is moved out by the main gate. Server console: `portal`, `portal open crypt`, `portal close`, `portal time <min>`; `status` lists every world. Fixed: the dedicated server crashed on start (it printed the world's size before the world existed). net_test "a realm server".
- Combat tuning (2026-11-20, Eddie: "poise triggers too often", "sprint isn't noticeable"): every poise pool is 3x (`combat::POISE_SCALE`: players' base and per-kg, npcs.toml values scaled at spawn, refill 3x so it refills in the same time); hits do the same poise damage, so staggers and knockdowns take 3x the hits. Sprint is twice a walk (60, was 50), for NPCs too.
- Portal sliver fix (2026-11-20): the deep stencil box behind an opening (there so walking through never blinks) only draws while the camera is passing through it; from beside a gate its side could show the far world past the arch. Script command `atportal dx dy dz` (relative to the first portal's foot) for shots at a portal.
- Portals from both sides (2026-11-20): an end's back can be a wall, go straight through, or turn round to the far front; the portal gun stands ends on the ground, open both sides; dungeon gates open from behind too. Bodies part way through show on both sides (cut at the surface, a copy coming out). Portal views only draw what's seen through the opening. `seamless_test`.
- Seamless dungeon gates (2026-11-20): the gate by the spawn shows the crypt through its arch once open, and you walk in and out with no fade; NPCs follow through. Bodies move between worlds (`Worlds::transfer`). `seamless_test`.
- Seamless portals, first piece (2026-11-20): the portal gun (dev kit) puts the two ends of a portal on walls; you see through one into the room at the other (it moves with you) and walk straight through, turned to match, still moving. One way or two way. Same world only so far. `seamless_test`; `VOXELRPG_SCRIPT` test scripts with screenshots.
- Several worlds at once (2026-11-20), step 7 of `docs/world/dungeons.md` begun:
  - Every open world has its own size, settings (world.vxrp), clock and simulation; `server/Worlds.h` runs them together (the one you're in drawn, the rest headless), sleeps and closes empty ones after a minute, keeps the realm's main world open.
  - Gates open their far side as you walk up, so going through is a blink; the world you left keeps running.
  - Gates can be used from further off (12 voxels, 36 looking at one), with a prompt.
  - `worlds_test`.
- Portals and instances, step 6 of `docs/world/dungeons.md` (2026-11-20), single player:
  - A gate by the spawn (New World > Portal), opened at its menu onto a fresh Undead Crypt instance; walk through with a fade and back by the crypt's own gate (or its exit once the boss falls).
  - Instances live in the save (`instances/<id>`), last an hour (5 minutes after the boss, 30 s once closed), warn at 10 and 1 minute, show their clock, move you out and delete themselves.
  - Older worlds get a gate by their spawn too (set `portal=off` in world.vxrp to stop that).
  - `portal_test`.
- The first boss, step 5 of `docs/world/dungeons.md` (2026-11-20):
  - Giant bodies: `look_scale` makes a person bigger in every way (drawn, hit, collision, ragdoll, weapon, steps, mass).
  - The Crypt Lord: 1.6x, a greatsword with wide sweeps, a slam whose shockwave runs along the ground (jump it), a charge from afar; a faster second phase below half health.
  - The arena bars its doorway during the fight, opens more coffins in phase two, and clears the dungeon when the boss dies (saved; the exit glows).
  - A boss health bar across the top of the screen.
  - Fixed: an NPC standing still dropped an attack it asked for (its physics was skipped while resting).
  - `boss_test`; `tile_test` catches stale tile data.
- Ranged combat, step 4 of `docs/world/dungeons.md` (2026-11-20):
  - Arrows: real projectiles with gravity, reactions like swings (a full draw stumbles), blocked by a guard, dodged by a roll, stuck in walls.
  - The short bow: light a quick shot, heavy held to draw; aims where the crosshair is; a dodge cancels the draw; slow walking while drawn. A bone dagger.
  - The skeleton archer: bones on the human frame (`look_bones`), keeps its distance and shoots with a telegraphed draw, leads you, backs off, pulls a dagger when cornered. In the hall and pillar rooms.
  - `bow_test`.
- Known (2026-11-20): sky specks still show through dungeon walls at night (stars behind pinholes; Eddie's screenshot), and from inside the rock above the dungeon you see through it. Options: no sky in enclosed worlds (per-world sky, black); a screen-space pinhole fill (a sky pixel walled in by near depth on both sides takes its neighbour's colour); T-junction-free meshing; keeping the camera out of solid voxels (and a dark screen when the eye is inside one).
- Bigger dungeon rooms (2026-11-20): the starter rooms are 64-128 voxels across (the arena 128), the layout grid 112 x 20 x 112.
- Dungeon contents, step 3 of `docs/world/dungeons.md` (2026-11-20): `dungeon/Run.h` brings a Dungeon world's markers alive.
  - Spawners by rule (enter / sight / boss), coffins bursting as you pass, the boss (a stand-in `crypt_lord`) when its arena is entered, empty chests put down.
  - Secret walls that crumble after 4 light hits (a heavy counts double).
  - Kept in `dungeon.dat`; run by the game or the server, never a client.
- Light (2026-11-20):
  - Settings > Graphics > Light fade: Gentle (the new default) carries torch light out to its full baked reach instead of fading out at two-thirds; Classic is the old squared curve.
  - Chandeliers and braziers in the big starter rooms.
  - `light_bench` profiles the bake: a longer baked reach costs about 2x at 2x reach, 3-6x at 4x, plus 25-95 MB per worker thread. Real-time lights are the plan for long reach.
- Pinholes (2026-11-20): specks of sky showed through walls where merged faces meet (T-junctions). Each corner of a merged face now carries which way its edges run (`ChunkVertex::pad1`), and `chunk.vert` nudges it a hair outward, more with distance.
- Dungeon generator, step 2 of `docs/world/dungeons.md` (2026-11-20):
  - `dungeon/Layout.h` grows a crypt from the tiles: portal room, a main path of 7-9 rooms with corridors between, down a stair halfway, the boss's arena at the end, 3-5 side rooms, dead ends on spare doors. Every tile agrees with its neighbours' sockets (the WFC rule), with backtracking and retries.
  - The Dungeon world type (New World > Type: Dungeon, with a map of the layout): solid rock with the dungeon through it; you arrive in the portal room.
  - Debug layer `dungeon` (each tile by its part, the main path, walled-up doors) and console `dungeon` (info, map, tp <n|portal|stair|boss>).
  - `dungeon_test`: 60 seeds, sockets, overlaps, reachability, determinism, the world's chunks, and walking portal-to-boss with the pathfinder.
  - Rooms look dim in the screenshots; torches may need adding or brightening.
- Dungeon tiles, step 1 of `docs/world/dungeons.md` (2026-11-20):
  - The tile format: `dungeon/Tile.h`, a blueprint with a `[tile]` table and a `.vxvol` voxel layer. Blueprints keep `voxels` and `[tile]` too.
  - The grid in half cells of 16; sockets wall / door / open / shaft per outside face square; turns and mirrors.
  - Marker blocks (spawner, chest, portal, exit, boss, coffin, secret; textures from `tools/gen_marker_textures.py`).
  - The crypt's generated starter set (17 tiles, 68 placements, `data/dungeons/crypt/tiles`).
  - Building tiles from the console in any world (`tile new | edit | socket | marker | kind | weight | save | showcase | starter | list | done`) with a `tiles` debug layer (the grid, sockets, markers).
  - `tile_test`. The hammer's Tile mode and a ready-made workshop world come later; the console covers them for now.
- Character-action combat (2026-11-20, Eddie: "closer to Metal Gear Rising, Black Myth: Wukong, DMC"; weight from enemy reactions and feedback, not physics):
  - Reactions: every hit on a regular enemy interrupts it and puts it in hitstun (no control): flinch (lights), stumble (heavies, combo enders: a long slide), launch (the sword's heavy: thrown up; air hits keep it aloft, 5 at most), slam (air heavy / club heavy: driven into the ground and bounces; on the ground it falls), knockdown (the ragdoll). A full charge makes a reaction one stronger. Knocked into a wall: pinned 0.6 s. A heavier body slides less. `armor` in npcs.toml (guard 1) shrugs off weaker reactions; poise still wears down and breaking it staggers. Damage is flat per attack (no speed scaling).
  - Several hit windows per swing (`hits = [[a, b], [c, d]]`; the staff's third light spins through twice).
  - Players: stagger and knockdown take your input (presses meanwhile are dropped); hitstun on you is 0.65x; untouchable while getting up and 0.6 s after; a dodge rolls out of getting up; a jump cancels like a dodge; enemies don't hit a body on the ground.
  - Perfect dodge: rolling or backstepping just as a hit would land slows the attacker and its friends near by to 0.3x for 1.6 s (blue outline, sparks, a buzz).
  - Turns: fight styles in npcs.toml. Duelist (bandit, swordsman, guard): one attacks at a time, a 0.8-1.5 s pause between turns, the others wait 24 voxels off and keep moving; the next one comes in partway so you see it coming. Pack: two at a time, quick turns. Horde (the undead): five at once, no turns, close and pressing, no guard or rolls.
  - Feedback: camera shake (Settings > General > Camera shake, off to 2x), slash trails behind blades, an impact flash at every hit, wall dust, damage numbers (Settings > General > Damage numbers; your hits, hits on you, gold for big ones, with the combo count).
  - Every hit event now carries its reaction, hitstun, direction, bone, combo, charge and which hit of the swing, for anything that wants to listen (damage numbers are the first). New events: WallHit, PerfectDodge.
  - Debug: a "fight" layer (rings, who's attacking / next / waiting, the pause before the next turn, every body's reaction and hitstun, juggles, slowed, getting up) and a "feel" line in the F3 panel.
  - Next: air combos for the player (juggle follow-ups), feints and roles for waiting enemies, an aggression budget instead of a fixed attacker count, recorded hit sounds, a hit-reaction animation set to replace the ragdoll wobble, the network sending reactions (clients don't see them yet beyond what the bodies do).
- Combat feel pass (2026-11-19, Eddie: "combat is a little too noodly. Players need to move more with attacks"):
  - Root motion: every attack has a `step` (voxels over lunge_time, fast at first, stopping sharp). A player's swing at a foe ahead stretches or shortens (up to 1.6x) to stop just inside its reach; at anyone else (a dummy, a villager) it only cuts short. An NPC's step stops at the edge of its reach and never stretches (a crowd round you doesn't pile in); every step stops short of a third body in the way.
  - Rotation window: during the wind-up the swing turns toward the target (or where you face) at `track` deg/s (720; NPCs at 0.6x), locked from the hit window on.
  - Hit-stop: both bodies hold still (pose too) for 0.07 s a light, 0.13 a heavy, less on a block, longer charged; the parry clash 0.16. The target's outline flashes "hurt" and the attacker's "struck"; the hit sound plays at the contact point.
  - Knockback: a hit whose poise holds shoves the target (eases out over 0.25 s); poise at zero still ragdolls.
  - Dodge cancels a light any time but its hit window; heavies, plunges and casts are committed until cancel_from.
  - Sprint carry: a light or heavy started at a sprint keeps some of the speed. Heavy charge: hold the heavy and its wind-up waits at `charge` for up to its time; full charge 1.6x damage and poise.
  - Inertialization in CharacterAnimator: on a change (an attack starts, the combo's next swing, a dodge cancel, a landing) the pose starts where the body was and the difference fades over 0.2 s. No library: a few lines.
  - Controller rumble (Windows, XInput loaded at run time; Settings > General > Controller rumble: off, light, full): a buzz when you land a hit, a thud when hit, on blocks and parries. Console `rumble`.
  - Particles (`render/Particles.h`, `ParticleRenderer.h`, `data/registry/particles.toml`; Settings > Graphics > Particles: off, fewer, all): hit sparks and puffs at the contact, block sparks (wood chips on a shield), parry flash, guard and poise breaks, slime splats, death dust, dust from an attack's step, dodges and hard landings. Console `particle <id>`.
  - Slower human enemies: `reaction` (the wind-up they must see before answering; a quick light lands first), `read_chance` (sized up once per swing; it used to roll every tick, so they nearly always answered), `turn_speed` (they turn to face you, so a sidestep buys a flank), longer `alert_time`.
  - Settings split into General / Graphics / Sound pages.
  - Next: a gap closer (a grapple tool or spell, with a weapon attack while connected), NPC charged heavies, tune by feel in game.
- Talking with a controller (2026-11-19, Eddie: "everything in survival has to work with a controller"; options on the D-pad, never mixed up with an attack): while a talk box is open the pad drives it, not the body (input menu mode: no swing, jump or dodge; the body stands still for keys and mouse too). D-pad up / down picks a question (highlighted), A asks, B leaves. Keyboard the same way: arrow keys pick, Enter asks, {interact} leaves (not the number keys: in a fight they use a slot's item). The box's hints follow the device used last
- Frame drops in villages, round 2 (2026-11-19, Eddie: "still heavy frame drop in villages … villagers must be doing it"). Measured with tests/village_perf.cpp (an island village, 9 villagers and 3 guards, a day): up to 10 ms a tick on average and 70 ms spikes, now 0.2 - 1.2 ms and about 6 ms at worst:
  - Path searches: a search that found nothing was retried every tick (an empty result skipped the wait); a good path was searched again every 2 s (now 8); one search a tick at most (was 2); a villager's searches look at up to 900 spots (a partial path past that); the pathfinder reads the voxels it needs once per search, by column, as bits (it asked the world for the same voxels hundreds of times), and remembers its jump checks
  - Idle NPCs: one standing still on firm ground skips its body physics (looked at every half second)
  - Voxel look-ups everywhere (physics, paths, everything): compressed chunk data keeps an index of where each 1024 voxels start, so a look-up is a few steps instead of a search of every run
  - Doors: a small edit (a door swinging) is spliced into the compressed chunk data instead of expanding and recompressing a 128-voxel cube (5 ms → under 2 ms a swing). The game still relights and remeshes the chunks round a door when it moves: the next thing to look at if villages still stutter
- Villages on the island, talking villagers, guards, spawn tuning (2026-11-19, Eddie: "Do 1, 3 and 4"):
  - Villages at the island's sites: every village marker the island generator places (the clifftop village, the plains hamlet, the canyon village) is built from blueprints, with its villagers and guards, the first time a player comes within 420 voxels and the ground round it has loaded (GameSession::tickVillages; single player and the dedicated server). Built once (villages.dat). The generator now levels the ground by distance to each site (flat to 110 voxels, easing back by 170) instead of a small cobbled plaza; a few layouts are tried per site and the fullest built. Console `villages` lists the sites and how far each is
  - Fixed in the village generator: a church that couldn't fit by the square took the place of every other building (a village of only its square); natural trees and rocks on a lot are cleared first
  - Talking: {interact} on a villager or a guard opens a box with its name and what it says, spoken in its voice; 1-4 ask: what do you do here (by job), any news (roaming enemies near the village and which way, the night, or all quiet), who lives here (its neighbours and where to find them), goodbye. Lines in data/registry/dialogue.toml (game/Dialogue.h). The UI font has the glyphs it lacked (' ? ( ) + ; = % & * $ @: tools/gen_font_glyphs.py)
  - Guards: one per 3 villagers (1-3, villagers.toml), walking from the square out each road and back. A hurt villager calls every friendly fighter within 160 voxels on whoever did it (a player too)
  - Roaming spawns: an Enemies row on New World (a toggle in a flat world's Extras row); a "spawns" debug layer (F3, `debug spawns`): the ring round you where they may appear, the spots tried in the last 20 s, green with the group that came, red with why it was turned down
  - Frame drops in villages (Eddie): an NPC with a goal no path could reach searched again every tick (10 ms a tick at a village's evening); now it waits 3 s before searching for the same goal again (0.2 ms)
  - Villagers back from a fight find their way: which building one is in is judged by sight too (it sees the inside spot and not the outside one)
- Roaming enemy spawns (2026-11-19, Eddie: "just do roaming spawns for now", a world setting toggled from the console):
  - Groups turn up around each player out of sight (70-120 voxels away, often ahead of where they're going), every minute or two by day and more often at night, never more than 6 roaming near you (9 at night). What comes depends on the biome, the time of day and the distance from the world's spawn: bandit scouts on plains, in forests and along roads, a bandit warband farther out, slimes in swamps and woods (a lone one anywhere by day), the restless dead at night anywhere, hordes of them in the swamps and moors farther out. Never in water, under a roof, near anything built (villages, camps, your own buildings), near a villager or guard, or near the world's spawn. A roaming NPC far from every player for 30 s goes again
  - Everything is tunable in data/registry/roaming.toml (settings and groups); `roaming reload` takes changes without restarting
  - A world setting: `roaming=on|off` in world.vxrp; left out, on for island / classic worlds, off for flat and dev worlds. Console `roaming on|off` (saved at once), `roaming` (on or off, day or night, the biome here, how many are near, what the last try did or why nothing came, the last group), `roaming now` (try a group at once), `roaming clear`, `roaming groups`, `roaming reload`. The dedicated server's console: `roaming`, `roaming on|off`, `roaming reload`
  - Test: tests/roaming_test.cpp
- Villagers, steps 1 and 2 (2026-11-19, Eddie: "Go ahead and do it"):
  - Every place in a bed gets a villager when a village is built (console `village`, New World's village): a home (its bed, behind its door), a job if a workplace is free (data/registry/villagers.toml: smith → smithy, priest → church, storekeeper → storehouse, carpenter → workshop; jobless ones keep house), a name ("Ada the Smith"), a look, its haunts (the square, the well, the church, the hall). Saved in npcs.dat (`name`, `life`). Hurt, a villager runs (flee); awake, it is alerted by enemies and noises as before
  - A day (npc/Routine.h, the "routine" brain state): asleep 22-6, at home in the morning, at work 8-12 and 13:30-18, out at midday (the square, a haunt), out or home in the evening; each one up to 3/4 hour early or late. Through doors: it opens a door, walks through, shuts it behind it (or keeps trying if someone is in the way; a door never swings through a body any more); between buildings it walks its path to the road and the roads through the square, not across lots. In bed it lies on its back, head on the pillow; it gets up beside the bed. At work it stands at its station (a forge, the altar) and shifts about a little
  - Villages, for walking: a doorstep (a ramp of the path's stuff, or level out to the path) at every door, since floors sit above the ground; the townhouse's table moved off its front wall (the aisle was too narrow to walk); which side of a door is inside is worked out from the walls (the smithy's door opens onto its forge, not the street)
  - NPC walking: the pathfinder walks up stairs (a 16 in step); a slow walk isn't taken for being stuck (no more hopping)
  - Console `village` lists each villager and their bed. Test: tests/villager_test.cpp (SEED=n for another village; VERBOSE, NAVMAP, PF, PIECES, TOPS, SLICE for looking into one)
- Village buildings, furnishings and villages, refined (2026-11-19, Eddie's list: building polish first):
  - Roofs, floors and gables in palettes: two new roles, roof (thatch, tiles, slate …) and floor; gables take the wall's block. Every curated palette has them, so a palette swap turns thatch into tiles. Floors are any whole feet to 40 x 40 ft (one piece ceils a hall); roof slopes any length along the eave (Pieces tab: Length); a 12 ft run roof and 24 ft gable for 24 ft halls
  - Openings: `arch = true` rounds a doorway's or window's top (a door fits under the arch); `glazing = "mosaic"` fills a window with stained glass in diamonds (red, blue, amber, green) with a stone mullion and transom. New walls: Arched Window Wall, Stained Glass Wall (lancet), Arched Doorway. Holes are kept centred so a wall turned end for end keeps its hole where its door is
  - Furnishings (tools/gen_furnishing_textures.py: wool in four colours, a rug, book shelves, iron, gilt; blocks 127-134): pews, chairs, stools, long tables (oak or dark wood), beds and double beds (red, blue, green), nightstand with a candle, wardrobe, bookcase, barrel, crate, rugs, aisle runner, flower box, altar, dais, lectern, candle stand, table candle, well, fence
  - Lights: Wall Sconce and Wall Lantern (part light_wall: aimed at a wall's side they sit flush with their light toward you) and a Chandelier (light_hanging: hangs under the ceiling aimed at)
  - New village buildings, built piece by piece in tests/blueprint_test.cpp: a Church (24 x 40 ft, 16 ft walls, stained glass down both sides and behind the altar, arched door, slate roof, dais, altar, lectern, candles, 16 pews, runner, chandeliers, sconces), a Family Home (16 x 16 ft: double bed, child's bed, nightstand, bookcase, wardrobe, chest, rug, hearth, table, chairs, bench, barrel, crate, lanterns in and out), a Townhouse (two storeys: kitchen below, stairs, bedroom above). The older buildings got lights inside and a lantern by the door
  - Palettes can be tagged (palettes.toml `tags`): a village dresses a building with a palette sharing one of its tags (the church: Chapel Stone, limestone and stained glass), and never picks a tagged one for the whole village
  - Villages: lanes branch off the roads (more lots), the church faces the square from the side no road leaves by, a path runs from every front door to its road, a well stands by the square, lantern posts line the roads; New World's village waits until its ground has loaded (it used to build only the square on low view distances)
  - Buildings on slopes (Eddie): a blueprint's ground isn't levelled flat any more. Its floor sits where the foundations can take the slope (flat ground: 2 ft buried; a slope up to the foundations' height: the floor at the high side, the low side's foundation showing; steeper: halfway, cut and filled), and site prep only cuts ground above the floor and fills below the foundations' underside, leaving the rest for the foundations to sink into, with a blended ring (terrain::seat). Villages take lots up to 10 ft of slope (was under 5)
  - Roads and paths on hills: each road's level comes from the ground averaged across it and over 4 ft either way, kept to a 1 in 3 grade so it climbs in an even ramp, starting level with the square (lanes level with the road they leave); a 4 ft verge each side slopes back to the ground (no cliffs or banks). Paths start at the doorstep (the floor) and ramp to the road (terrain::stripProfile, layStrip). tests/blueprint_test.cpp "on a slope"
  - Fixed: the smooth roof slab of any roof turned away from its first rotation was drawn off to one side of its voxels (RoofRenderer used the origin as the box's corner)
  - Test builder: `Builder::at()` (exact placement, what locking and nudging the hammer does), specs on every call, `facing()`; VOXELRPG_DUMP also writes `<name>_styled.txt` dressed in a palette (VOXELRPG_PALETTE)
- Plants and water, first pass (2026-11-18), each with a Settings toggle back to the plain look (Plants: Plain / Natural, wind; Water: Plain / Moving; settings.toml [world]):
  - Plants (shaders/chunk.vert): each plant's crossed pictures nudged off its grid spot (up to 0.4 voxel, the same every time), lit as a rounded clump (the normal leans out toward the edges, darker in among the stems), and swaying in the wind: one wind over the world (render/Wind.h) that turns and comes and goes over minutes, felt where it's open (the baked sky light: walls, cliffs and overhangs shelter), not under leaves (the canopy), more on high ground, with gusts rolling across the land downwind and each plant its own flutter
  - Water: rivers run downstream. The generator knows its rivers (TerrainGenerator::flowAt: from each river segment's high end to its low, faster where it drops; canyon rivers too); the light bake samples it into a flow map per column (light::ColumnLight::flow, 2-voxel cells) and the chunk shader moves the surface along it with streaks of light; falls at river steps run down their faces; still water only drifts. Console `river` takes you to the nearest running water
- Window glass (2026-11-19): glass blocks are one flat see-through sheet through the voxel (blocks.toml `render = "pane"`; render/Mesher.h panes: turned along the wall it's set in, a row of panes is one quad), drawn after everything solid, far sections first, with dual-source blending (OpenGLRenderer::beginPanes, shaders/chunk.frag): the lead and frame are solid, the glass lets the world behind through tinted by its colour, with a sheen at grazing angles. `filter = [r, g, b]` colours light passing through it, like leaves tint the sky green: the bake carries the colour of the glass the sky came through (world/LightBake.h SectionLight::tint, a 3D texture per section, only where there's tinted glass) and filters lamp light through it per colour, so a red window throws red light into the room. New blocks: stained glass red, amber, green, blue (ids 123-126), in the palette editor's glass choices. tests/glass_test.cpp
  - Settings → Glass: Plain (cubes, as before) / Panes; the light's colour through glass stays either way
  - Next for glass: coloured shadows on the floor in the shape of the window (now the whole room takes the colour), panes in the hammer's ghost
- Roofs drawn smooth; the hammer's ghost preview (2026-11-19): Settings → Roofs (Plain / Smooth, settings.toml [world] roofs). render/RoofRenderer.h + shaders/roof.*: each roof piece's voxel steps get one sloped slab drawn over them (top through the steps' outer edges, a smooth underside through the inner ones), with courses across it (tiles staggered with joints, slate, thatch with a ragged lip and combed streaks; each row a wedge that catches the light at its lip and sits in the shade of the row above; the block texture shifted row to row), and overhangs: the eave 3 voxels out and down past the wall, the verges 2 past the gable, with fascia, barge boards and soffit, except where another roof piece carries on. Draw-only (the voxels are unchanged), lit per vertex from the baked light like props. The hammer now shows the piece itself before placing: a see-through ghost of its voxels in their real blocks (PropRenderer::drawGhost), and a wall with an outside gets a yellow arrow out of its outside face, so inside and outside are clear before it goes down
  - Next for roofs: ridge caps where two slopes meet, hips and valleys for corners, roof blocks in palettes, a little sag and moss on old thatch
- Made pieces, palettes, foundations any size (2026-11-19): walls, doorways, windows, posts, doors and foundations are drawn by generators (StructureRegistry::make) from a per-piece spec (game/PieceSpec.h: sizes and a block per role), kept on each placed piece (structures.dat `spec=`, blueprints, the network). Exterior walls are 3 voxels thick: an outside finish (timber framing with braces, a stone plinth, an inlaid band, a frame) over the core, an inside finish (paint, panelling to a rail). The build menu's Pieces tab sizes the chosen piece: wall width, one height for every wall and post (a storey matches), the doorway or window and its sill, a foundation's width, depth and height in whole feet; a door is never under 3 x 7 ft, and a door snapped into a doorway takes its size. One of each piece is in the menu (the 2 / 4 ft walls and 2 - 10 ft foundations stay for saves and blueprints). Bigger pieces cost more (by size). Palettes (game/Palettes.h, data/registry/palettes.toml): what walls, posts and doors are made of, picked once: a block for wall, posts, beams, base, inlay, inside paint, panels, glass, door, and the finish for plain walls. Seven curated (Tudor, Ochre Farmhouse, Fieldstone Cottage, Brick Townhouse, Birch Lodge, Desert Sandstone, Slate Keep); the Palettes tab equips one, edits it (< > per role, with a picture of a doorway, window wall and inlaid wall in it, outside and in), makes new ones (saved to data/palettes/; Reset brings a curated one back). Villages take one palette for the whole village (by seed; console `village [seed] [roads] [length] [palette]`, `blueprint place <name> [turns] [palette]`); the Blueprints tab's style has a Palette row. The Copy tool keeps one palette per different look in a blueprint and, when some never disagree, asks before merging them (only on the blueprint; the building is never touched). New blocks with textures: whitewash, ochre plaster, dark planks, fieldstone, herringbone bricks (tools/gen_palette_textures.py), timber post / beam, wainscot, leaded glass (tools/gen_wall_textures.py); ledged and framed doors; columns with a stone foot and a cap. tests/piece_test.cpp
  - Next: gables, floors and roofs in palettes (roof tiles / thatch / slate as a role), a typed name for new palettes, log and fire shaders (asked for with the wall work; each with a toggle back to plain)
- Builder's Hammer takes pieces down; plank texture; steering view (2026-11-19): the hammer's right button is a tap for the build menu, and HELD on a placed piece (a wall, a floor, a door, a station) for 0.6 s it takes it down — a bar shows it, Survival gets the cost back, what rested on it falls (as breaking it always did); the aim text says "hold {use_right}: take down". A new wood plank tile in every pack (tools/gen_planks.py: four boards, dark gaps, staggered joints, grain, nail heads, a knot; each pack's own wood colour). debug steering now draws a ring round each fighting NPC with a spoke in toward it on each of its 16 ways, as long and thick as that way's weight and coloured blue → yellow → green as it grows; red spokes out from the ring where danger wins; the way it took in white
- Sound, first pass (2026-11-19): audio/. miniaudio (fetched like the other libraries; audio/AudioEngine.cpp is the only file that compiles it) with our own mixer. Everything but menus plays from where it happens: distance, which ear, a little duller behind, and muffled through the voxels between by material (audio/Acoustics.h: a ray stepped through the grid; stone stops a lot, wood less, leaves and grass almost nothing; the highs go first), ten times a second per sound. No recordings: effects are built from the material (audio/Sfx.h, audio/Materials.h, data/audio/materials.toml): footsteps by what's underfoot (and a rustle walking through grass), landings, blade swings as the hit window opens, spell whooshes, hits, guards (a shield knocks, a blade clanks), blocks breaking and going down, doors, chops, blasts, slime squelches. A wind bed that swells with the gusts where you're exposed (sky light, canopy, height). Voices: a formant synth (audio/VoiceSynth.h: a glottal buzz through four vowel resonances; text becomes mumbled syllables with the line's rhythm and tune; the same line always sounds the same) that also gives a mouth track: faces open their mouths with it (FaceComposer paints shut / open / wide). The character creator's Voice tab: pitch, tune, size, speed, breath, rough, nasal, loudness, style (soft / chirpy / grunty), a line to type and Speak, New voice; sliders speak when let go. Voices are saved with the look (look_voice) and sent to other players. NPCs: npcs.toml voice (varied per NPC) and barks (spot, hurt, die, greet, idle), said from the mouth with no dialogue box; players grunt when hit. Settings → Sound: volume, effects, voices, wind, through walls (plain / muffled). VOXELRPG_NULL_AUDIO=1 runs on a pretend device (no sound card). tests/sound_test.cpp
- Item kinds and slots, named (2026-11-18): game/CombatKit.h. Weapon slot (a loadout's primary): weapons, and tools that fight — the axe. Off hand: shields, weapons, spellbooks. Ability slots (X / Y / B and the 8 quick options): spellbooks and anything with a cast — not tools (an enchanted tool may get a cast one day, and then fits). Charm slots: charms. Tools stay in the hotbar. Before this the X / Y / B and quick slots took anything but dev items (a pickaxe could go in). An old save's misfit is taken out (CombatKit::tidy). In game: hovering an item shows its kind and where it goes ("Tool - used from the hotbar", "Tool and weapon - the hotbar, or a Weapon slot", "Spellbook - ability slots, quick options or off hand" …: CombatKit::itemKind); a refused drop says why in red; the loadout panel labels its rows Weapon / Off hand / Ability slots / Charms. Holding Start (or Left Alt) shows, highlighted above QUICK, Select + Start (Esc on the keys): pause menu
- Inventory controls panel (2026-11-18): under the Menu buttons in the inventory, the controls for the device used last (pad: D-pad / stick, A, hold A to drag, hold Y half, X equip, B back, Select + Start close; keys: drag, right drag, shift click, 1 - 0, swap weapons, close), button names from KeyText. The out-of-combat hints hide while a menu is up. Pad focus: left / right keep to the row (only what shares its height, else within half a row), and the stick counts only its stronger axis, so a sideways push no longer jumps a row (the character creator)
- Prompts name the real button (2026-11-18): ui/KeyText.h. Prompts are written with the action in braces ("Plank Door   {interact}: open") and drawn as whatever is bound to it now: the key's name with the keyboard, the button picture with the pad (combos as both: Start + LB for interact, Y + up for nudge up), in the layer in force — so they follow rebinding, the device, and the mode. Converted: doors, chests, stations, bodies to search, talking, the hoe, blast wand, the hammer's three lines (and LOCKED / let go), blueprints, every dev tool hint and status, the Copy prompt, notices, the build menu's help line, the inventory's help line (its own pad wording). Console / log text gets the key names (keytext::plain). {nudge} = arrows / D-pad, {click} = mouse / A, {button:A} = a pad button by name
- Out-of-combat controls rework (2026-11-18): Y no longer opens the inventory (Select + Start does). A tool that needs more buttons — the Builder's Hammer, and the Copy / Paste / Brush / Explode / Cube dev tools (PlayerInteraction::takesPad) — puts the pad in a tool layer over explore: B lets go / cancels (instead of sprint), the D-pad moves the piece (or sizes the tool), Y held turns D-pad up / down into up / down (tool alt; Right Alt + arrows on the keys). Layers now override only the buttons they use (pad::chain: tool alt → tool → explore; "both" always counts), so the Controls screen's Controller tab lists Tool and Tool alt too. Control hints, bottom right out of combat: what each button does with what's in hand (button pictures with the pad, key names with the keyboard); Settings → Control hints turns them off. Leaving a menu, the buttons still down from it (A on Resume, B) don't act in the game until they come up. Menus open with the focus on Resume
- Pad menus, focus layer (2026-11-18): every menu works with the controller (ui/PadNav.h). The screens stay mouse screens: each frame the rectangles they test the mouse against are noted (their hovered() helpers and drawButton call gNav.add), the D-pad / left stick moves a focus between them by position (gold outline), and while the pad is in use the screens read a stand-in mouse that sits on the focus. A clicks (hold A and move to drag a stack), Y is the right button (half a stack), X a shift click (equip / send across), B clicks the screen's Back / Resume / Cancel / Close or closes it. Sliders and < value > choices take left / right (Settings, Character). Long lists (Controls, Dev Menu) scroll as the focus reaches their edge, then let it out at the end. In menus the pad's play buttons are off (only Select + Start, which closes the inventory). Waiting for a key on the Controls keyboard tab, B gives up. Text boxes (world name, server address, names) stay real-keyboard only (Eddie, 2026-11-18: no on-screen keyboard for now; if it comes back: generated names / recent servers / paste first, then a grid keyboard with console conventions). VOXELRPG_FAKE_PAD=<file> fakes a controller (the file lists the buttons held) for testing without one; VOXELRPG_NAV_DEBUG=1 logs focus moves
- Pad menus, first step (2026-11-18): Select + Start opens the inventory from anywhere (pad::chord; Select's draw / sheathe now fires on release so it can be half of the chord). The inventory's left panel (was a placeholder) holds the pause menu's buttons — Resume, Dev Menu (Test Play), Character, Controls, Settings, Save, Save and Quit (server: Disconnect) — the same list as Esc's pause menu (ui/PauseMenuScreen.h pauseButtons; main.cpp pauseButton handles both), and Controls / Settings / Character / Dev Menu go back to where they were opened from. An open chest takes the panel. The quick layer (Start / Left Alt held) works out of combat: the 8 quick options cast without drawing a weapon, shown at the right, clear of the hotbar. Fixed: out of combat, LB / RB held stepped the hotbar every frame (the wheel bindings were re-pressed each frame; the pad's held button rode along), which jittered the held-item animation. 
- Pad polish (2026-11-18): controller button pictures in the Switch style (data/ui/pad_glyphs.png, made by tools/gen_pad_glyphs.py; ui/PadGlyphs.h): the face buttons as a diamond with the one meant filled in, the D-pad with one arm, the shoulders (bumper and trigger each side) with one filled, the sticks, Select / Guide / Start. They read the same on any controller. Shown wherever a button is named once the pad was used last: the combat HUD (face buttons, shoulders, the weapon-set line, the quick layer), the inventory's loadout panel; the keys' names otherwise. The pad can be rebound: Controls → Controller tab (click a job, press the button; conflicts in red; reset), saved to data/controls/pad.toml (also editable by hand). The quick layer opens on whichever button QuickLayer is on. VOXELRPG_SHOW_PAD=1 shows the pictures with no controller (screenshots)
- Shield (2026-11-18): Wooden Shield (items.toml category "shield", shield = { block, cost, arc, parry }), in the starting kit and in both loadouts' off hand. In combat it's in the left hand and LT / Q guards with it, with or without a weapon: it stops the whole hit (a weapon's guard lets 10 % through), costs 0.6 × the stamina, covers ±100° (a weapon ±70°: a blow from the side gets past a sword, not a shield), and parries over 0.22 s. Its own guard pose (anim_map guard_shield = Idle_Shield_Loop). NPCs carry one with offhand = "..." (the Guard does). On a server: the loadout's off hands go up with the Loadout, and others see the shield (BodyState off; protocol VERSION 3). Model by tools/gen_held_models.py round_shield(). The slime got the toon outline (BoxRenderer::drawOutline)
- Spellbooks and the ice spike (2026-11-18): spellbook is a new weapon type (items.toml category "spellbook"): it goes in the X / Y / B slots or the off hand, casts its spell and is held while it does (a book model per spell, made by tools/gen_held_models.py; an icon from it). Windburst is now a spellbook. Ice Spike Spellbook: a shard from the chest along your facing (turning onto an enemy within 12 degrees: there's no aiming up or down), falling a little as it flies; the first body it meets takes 18 damage, poise and a knock; where it meets the ground it leaves ice (a new block) as a structure in the same registry as trees (structures.toml ice_spike, kind "effect", lifetime = 15) that melts after 15 s, never set down over a body. Any structure can have a lifetime now. Both books are in the starting kit (X: 4 steps between them). tests/spell_test.cpp
- Slime (2026-11-18), the second enemy type: in npcs.toml like the people (faction "slimes", hostile to people and players), with a body that isn't a person: 5 voxels tall, no skeleton or ragdoll (hits push it; its hit box is taller than it, so swings at a person's height still land). It gets about by hopping: still on the ground between hops, moving only in the air; a higher hop up a ledge its path needs. Same brain, paths and fight slots as the others; its attack is a lunge (a long hop at the target) and its range comes from how far that carries. It hurts whatever it touches that isn't on its side (8 damage, a shove, once every 0.8 s); a guard raised toward it blocks. Drawn as a stacked-box blob with eyes that squashes and stretches. The pathfinder can now jump up a ledge whose foot is no place to stand (it reaches over that cell): people benefit too. tests/slime_test.cpp
- Building and tools on servers (2026-11-18): every change a player's hands make is a WorldRequest (game/WorldActions.h: break, pickaxe cube, place a block or plant, door, hammer piece, blueprint, hoe, blast, axe hit). In your own world it's done at once; on a server it's sent (Request message) and the server checks it (the item is carried and right for the job, the spot within reach of the eyes, at most 20 a second, the hoe's and blast's cooldowns) and does the same code for that player. Costs are paid from the server's inventory; a blueprint is sent as its text, and in Survival its chests come empty (no items from nothing). What the server says ("too far away", "needs 6 Stone") comes back as a notice. Still local only: dev tools (Test Play's own worlds), chests (opening one on a server says not yet), the logs of a felled tree (on a server its wood goes straight into the pack)
- Data versions between client and server (protocol VERSION 2): the Welcome carries the server's names for its block and item numbers, and the client turns every number it gets or sends into the other side's (proto::IdMap: chunks, edits, the loadout, the item used, requests). Adding or reordering blocks or items no longer breaks a game against an older or newer server. A block the client has never heard of shows as stone if solid, else air; missing names are listed when you join. tests/net_test.cpp
- Controller layout (2026-11-18, Eddie's design; input/PadLayout.h is the whole table): any GLFW gamepad. Combat: LB sprint/dodge, RB light, RT heavy, LT special, X/Y/B use the slot's item, D-pad left/up/right cycle them, down the next weapon set, Start held + D-pad/face buttons the 8 quick options, A jump (at once), Start + LB interact (A no longer doubles as interact, 2026-11-18), L3 sneak (toggle), R3 lock on (right stick swaps targets), Select (tapped, acts on release) combat on / off, Select + Start together the inventory in either mode. Out of combat: LB/RB hotbar, LT/RT left/right click, B sprint/roll, X the tool's option, Start held the quick layer too; a hammer or dev tool in hand: the tool layer (below) (no Start pause: the pause menu's buttons are in the inventory's left panel). Keyboard stands in: 1/2/3 use, 4/5/6 cycle, X next set, Q special, hold Left Alt + 1-8 quick. Keyboard and mouse checked in game (2026-11-18): left / right click light / heavy, Q special, Shift sprint / dodge, Tab lock on, R combat on / off, I still opens the inventory in combat (only the pad has no menu button there); a weapon held in the toolbar (not drawn) keeps the number keys for the hotbar and Q as guard. The HUD and the inventory's loadout panel name the keys when the keyboard was used last ("4 5 6: next X Y B, hold LEFT ALT: quick"); keyboard.toml lists the new keys
- Loadouts (game/CombatKit.h, saved in player.dat), set up on the right of the inventory screen (Survival): armour and amulet at the top (other worn gear small below), then Loadout 1 and 2 side by side — primary weapon (the Weapon 1 / 2 equipment slot), off hand (empty: the primary blocks and parries), 3 items each for X, Y and B, 2 charms — and the 8 quick options (Start held) at the bottom. Drag items in; drag out, right click or shift click to clear. Nothing leaves the inventory: one item can be in several places. Slots highlight where the dragged item fits. Console `kit` does the same. LT: a spell in the off hand casts, otherwise guard (block, timed = parry), or `special = "heavy"` on an item. New item category `charm` (no charms yet)
- Windburst (items.toml spell, movesets.toml windburst_cast with effect = "windburst"): a cast animation, then a cone that throws bodies back, harder the closer, with poise damage so a body low on poise is knocked down. Spells are items in the X/Y/B lists; in the starting kit
- Combat HUD: the face buttons with their items, the shoulders with what they do now, the weapon set; the quick layer while Start (Alt) is held. Button names follow the device used last. `debug pad`: a controller drawing, lit by the pad or by the keys standing in for it
- Second enemy type: done (the slime, see above). Next for it: bigger slimes that split, a slime spawner, a proper model
- Server movement in step with the client (2026-11-18): the server moves a player one step per input it sent, never one it didn't (Simulation::setInputs): late frames wait, a burst after a hitch catches up two a tick, only a stall over a second drops inputs. The client waits for its first placement and its ground before predicting, corrects position and velocity together, and eases the camera over a correction (Human::renderOffset). Sprint-jumping with hitches: 22 corrections before, 0 now (tests/net_test.cpp)
- Starting kit in one file (data/registry/kits.toml) for the game, the server (unless server.toml lists its own) and the dev inventory: hammer, hoe, Blast Wand, sword, axe, spear, staff, club, pickaxe, shovel, jerkin, torches
- The hoe, Valheim style (T: level to your feet, raise, lower, gravel path), on world/TerrainOps.h; buildings are never touched; raise and lower stop 2 ft from your feet
- Blast Wand: a player tool (left: blast, right: big blast) for testing destruction in Survival
- Popups: one lifetime and fade for notices, the encounter banner and the review (game/HudScreen.h); the review goes as soon as you attack or a new fight starts
- Eye height: the first-person camera follows the character's height; the Face tab has an Eye height slider that moves the painted eyes and brows on the face (Appearance::eyeHeight). The Settings slider is gone
- Slopes cost time for every body (VoxelPhysics::slopeFactor): about half speed up 45 degrees, a little quicker downhill; npcs.toml `climb` per type; paths weigh climbing the same way, and the pathfinder no longer treats a 1-2 voxel terrace as a wall (tests/slope_test.cpp)
- Context steering for NPCs near their spot in a fight (npc/ContextSteering.h): 16 directions of interest (the straight line first, circling) and danger (other NPCs in the fight, walls and drops, the target's swing, closer than striking distance); every 3 ticks, staggered. `debug steering` draws the rays (green interest, red danger, yellow the choice, white the spot). tests/steer_test.cpp
- Building parts (2026-11-18): foundations 2, 4, 6, 8 and 10 ft square, all 4 ft deep, in stone or slate; 10 ft walls (2, 4, 8 ft long) with doorways (8 ft tall) and windows, in plank, stone, brick and plaster; gables, posts, beams, floors, 45 degree roofs (thatch, tile, slate), stairs, a door that fills the doorway. Each piece has a part, group and material (structures.toml `materials = {...}` makes one piece per material), so a piece swaps to another material in one call (StructureRegistry::swap)
- Stations, E opens a placeholder menu (ui/StationScreen.h): workbench, campfire (glowing embers), hearth (stone bricks round a fire), forge, anvil; furniture: table, bench, bed, lantern post. New blocks: slate, stone bricks, roof tiles, plaster, workbench top
- Hammer snapping (StructureManager::snapTo): walls go on the nearest edge of a foundation or floor and turn themselves, posts go in corners, doors into doorways, ceilings on wall tops, roofs on a ceiling's edge rising inward (or on a wall top), furniture centred where aimed, anything else flush beside the piece aimed at. Walls share corner voxels; taking one down hands the corner back
- Costs off for now: `costs = false` at the top of structures.toml (the costs stay written per piece; flip it to charge them)
- Blueprints (game/Blueprint.h, data/blueprints/*.toml): whole buildings as lists of pieces. The hammer's build menu has a Blueprints tab: "Copy a building" (click any piece, the whole connected building is saved, chests with their items), then place it anywhere: T turns it, the ground under it is levelled, and a style restyles it as it goes down (walls, roofs, foundations, floors, gables, posts by material; chests keep their items or roll a loot table; foundations sunk 0 to 3 ft). Each blueprint adds up its pieces' costs, ready for players placing huts or tents for a price
- Six village buildings, each built piece by piece with the hammer's snapping in tests/blueprint_test.cpp (run it with --write to remake them): small cottage, longhouse, smithy, storehouse, workshop hut, village square
- Villages from blueprints (game/Village.h): a square in the middle, 1 to 4 roads out of it, buildings along both sides facing the road, picked by tag weight, one style for the whole village, roads levelled along the ground. Console: `village [seed] [roads] [length]`
- Terrain operations (world/TerrainOps.h): flatten a box (with a feathered edge back to the old ground), a flatten disc (brush), level one column; shared by blueprints, villages and the console `flatten [radius] [level]`
- AGENTS.md: a map of the code for coding agents
- World types (Classic, Island, One biome) with the chart preview on the New World screen
- Island chart by wave function collapse (worldgen/BiomeCollapse.h): height levels per biome, neighbours within one level, quadrant themes, pinned peak and swamp, then elevation, rivers that run downhill, lakes, road and settlements on a layer over the land
- Per-biome relief (worldgen/BiomeTable.h): plains and moor mostly flat with scattered hills, forest rolling, mountains ridged, swamp hummocks with standing water; blended across borders
- Biome borders mix in a ragged band sized per biome; beaches follow height; swamp mud by water level; rivers and the road wind instead of following the chunk grid
- Terrain bake with erosion (worldgen/TerrainBake.h): the island's ground on an 8-voxel grid, cut by stream-power erosion (valleys and gullies where water gathers, ridges stay sharp), scree on the steepest faces, hollows drained or kept as lakes, streams traced from the water flow. New World option: Guided rivers (the designed river leads, streams join it) / Natural rivers / No erosion
- Bake runs behind a progress screen and is cached in the world folder (terrain.bake, rebuilt if the world's settings or the generator change)
- Rock formations: boulders, outcrops, spires and overhanging ledges in plain, volcanic and mossy stone, on steep ground, scree and by biome
- Wet banks along streams and lake shores (mud, bare earth, moss on rock)
- Water level with its banks: rivers held flat and stepping down, banks and lake rims brought to one voxel above the water (rock gorges and real cliffs keep their walls)
- Defined waterfalls: steep reaches become one 3 ft+ fall with a rock lip and face and a plunge pool
- Alcoves and overhangs hollowed into steep rock faces (sealed pockets filled back in)
- Decorations: bushes, big bushes, fallen logs, stone piles (plain, mossy, volcanic) by biome
- World Settings on the New World screen (worldgen/WorldGenParams.h): sliders for hilliness, mountain ruggedness, erosion strength and passes, scree angle, biome edge width, flat banks, streams, natural lakes, waterfall height, trees, rocks, bushes and logs, cliff alcoves, plus a weight per biome; defaults are the tuned values, saved in world.vxrp
- Stacked chunk sections: world is 1024 voxels (341 ft) tall
- Island elevation rework: hills, ridged mountain, sea cliffs, river valleys, lake basins, rock and snow by slope and height
- Distant terrain (FarTerrain): generator-driven height map out to the horizon, ocean, haze
- Builder's Hammer, structures (foundations, walls, doors), tree health and chopping
- Dev menu, dev tools, console commands, keybinding and settings screens
- Player model: stylised low-poly body generated from an appearance (3 builds, 3 heights, shoulder/chest/hip/limb/head sliders, 5 face shapes), code-driven animation
- Hair as voxels turned into shards (19 styles, including crew cut, undercut, slicked back, curtains, mohawk, mullet and bald); hats, ears and horns (5 extras) as their own separate shards
- Painted faces from the resource pack (19 eye styles, 5 expressions, blinking); toon shading; toon edge lines (Settings: Off / Lines / Lines + echo, Black / Tinted)
- View settings: Chunk distance (voxel chunks, 2–16) and Render distance (distant terrain, 16 chunks to the whole world)
- Pickaxes break a 6-voxel (2 ft) cube, on a grid unless Shift is held; dev Cube Tool places or breaks any size of cube (Up / Down, `/cube`)
- Character creator (Esc → Character): Body / Face / Hair / Outfit / Favorites tabs, themed by the resource pack; favorites shared by all worlds
- Animation clips (step 8): ozz-animation 0.16 + Quaternius Universal Animation Library 1 and 2 (CC0, 85 clips in data/animations), retargeted onto our 15 bones at load (retarget.toml). anim_map.toml picks the clips the game uses: idle, walk/run/sprint blended by speed (clip speeds measured from the packs' root motion, so feet don't slide), crouch, jump/fall, roll, guard, combat stance and sword attacks. Backstep, air dodge, flying and the axe swing stay code-driven. `use_clips = false` turns them all off
- Dev worlds: worlds kept in devworlds/ (README there) that never save by themselves: stages for enemy and item showcases. Esc → Save (save and stay, in every world), Save and Quit, and in dev worlds Quit without saving; closing the window doesn't save one either. New World: Save in Worlds / Dev worlds, and Start: New terrain / Copy a dev world (everything in it comes along; the preview shows its type, size, structures and NPCs). Load World lists Worlds and Dev worlds side by side. A "dev world" tag by the mode name. Settings → Auto save (on / off) for ordinary worlds
- Chests: a Wooden Chest (3 x 2 x 2 ft, wood with iron bands and a lock) is a structure in structures.toml (kind = "chest", slots = 50), placed with the Builder's Hammer, the dev menu or `place wooden_chest`. E opens it beside your inventory (left window): drag, shift click to send a stack across, right drag for half, 1-0 over a chest slot to move it to the hotbar; E or I closes. Broken with an axe like a tree (30 health, 1 per punch, full in Test Play); it drops 8 planks and everything in it. Contents save in chests.dat. New blocks chest_wood / chest_iron / chest_lock, drawn in all three packs
- Containers and loot tables: any entity can carry an inventory like a chest (game/Container.h: a capacity and an optional loot table). Until something reads it, it's only the table and a seed: nothing is rolled or saved. The first open / search / break rolls the table (data/registry/loot.toml: rolls, weighted pick, always + chance, nested tables) into ordinary items. NPC types take `pack` and `loot` (bandits, guards, villagers, the dead have tables); E on a body searches it ("Bandit  E: search"); a body that may hold something stays 5 minutes. Structures take `slots` and `loot` on any kind; a Bandit Stash chest rolls bandit_stash. A chest built with the hammer starts empty (building is no way to make loot); one placed by `place` or a world rolls. Console: `loot` lists tables, `loot roll <table> [n]` tries one, `loot <table|none>` re-arms the chest you aim at. Pause menu buttons now really widen for long labels
- Dev world chests: New World → Kit: Showcase chests (new dev worlds; on by default) lays out a labelled row (Weapons, Armour, Tools, Blocks, Decor) 8 ft ahead when you arrive. Showcase chests give a copy of what you take and never run out (Delete removes from the shelf; broken, they spill nothing). Chests can have a label (aim text and panel title). Take all / Store all buttons on every chest panel. Console `chest`: info, fill <kinds or items>, clear, name, showcase, loot, kit. devworlds/README.md covers it
- Item icons from models: tools, weapons, dev tools and worn gear show their real model in every menu (hotbar, inventory, equipment, chests, dev menu), drawn once at load on the CPU (render/IconRaster.h: lit, smoothed, outlined) into one sheet (ui/ItemIcon.h buildItemIcons; F6 redraws). Held items lie on the diagonal, gear is shown as worn. New held models for every tool and weapon that had none, made by tools/gen_held_models.py: three pickaxes, two shovels, hoe, builder's hammer, club, spear, a new quarterstaff item (no moveset yet), and a gem-tipped wand per dev tool. Held in the hand too
- Worn gear on the body: items.toml `gear = { shape, color, trim }` (character/GearLook.h); CharacterModel builds each piece as lofts just outside the body part it covers (from the body's measurements, `CharacterModel::Fit`), so it fits every build, height and slider and moves with the ragdoll. Shapes: cap and helmet (hide hair and hats), jerkin, mail, cuirass (pauldrons), gauntlets, greaves (knee cops), boots, pack (bedroll, straps). NPC types can wear gear (npcs.toml `wear`): guards in helmet, mail, greaves and boots, bandits in jerkins, swordsmen in plate
- New weapons with movesets (movesets.toml): club (slow blunt blows, heavy poise damage, an overhead knockdown), spear (long narrow thrusts and a lunging heavy; light reach 25 voxels against the sword's 19) and quarterstaff (fast three-hit chain, 22 reach, a low wide knockdown sweep). Attacks can set grip = "thrust": the held item turns about the fist to point along the thrust (its model's `thrust` direction), in drawing and in hits alike (HeldModelDef::turn, Pose::heldTurn). Spear thrusts play Punch_Cross
- Parry: a guard raised within 0.18 s of a hit parries it: no damage, no stamina, the attacker's swing is knocked aside and it is exposed for 1.1 s (can't attack or guard, orange outline). A hit on an exposed body is a riposte: 2.5× damage and a knockdown. A guard held up longer blocks as before. The plunge's slam can't be parried. Outline effects parry / exposed / riposte
- Lock-on (TAB, game/LockOn.h): holds the camera on the body nearest the middle of the view (hostile ones first, within 70 voxels); you face it, A / D circle it; a quick sideways mouse flick switches to the next body that way; lets go on death, past 100 voxels, or out of sight for 2 s. A gold diamond marks the target
- Foundations remade: the Stone Foundation is 8 x 8 ft and 4 ft tall (24 x 12 x 24 voxels, 96 stone). The first goes anywhere; one within 4 ft of another must line up with it (side by side, edges flush, corner to corner, or stacked), and the hammer snaps to the nearest one's grid within 8 ft: aim at a foundation's side for the next slot that way, at its top to stack, at the ground nearby for the nearest slot (StructureManager::foundationFit / alignFoundation). Snapping pieces (plank floors) line up with the foundation they're aimed at. The old 4 ft foundation still loads (out of the menu); a saved hammer selection of it switches to the new one. tests/build_test.cpp
- Server split, phase 1: a core library (voxelrpg_core: the world and simulation, no graphics) shared by the game, a new headless VoxelRPG-Server and the tests. server/GameSession.h is one open world (generator, voxels, physics, editor, structures, containers, woodcutting, the Simulation); the game's single player runs on it too. Staged saves (server/SaveStaging.h): a save goes into <world>/.staging and only a commit replaces the world's files (the replaced ones kept in .backup-1..3); a crash mid-commit is finished on the next open, an uncommitted set (a crash, a hostile session) is set aside as .staging-abandoned-<time>. Single player commits every save; the server checkpoints every 5 minutes and commits on stop or 'save'. server/ChunkKeeper.h keeps voxel columns loaded around every player with no meshing. VoxelRPG-Server reads server.toml (made with defaults: world, dev_world, port, max_players, checkpoint_seconds, default_trust), takes status / save / stop / quit-nosave, saves on Ctrl+C. NPC ids are saved and kept across reloads. tests/server_test.cpp
- Server split, phase 2 (networking core): net/Wire.h (bytes), net/Protocol.h (Hello, Input with the last 4 ticks for loss, Welcome with the world's settings and your player file, Modified columns, ChunkData, Edits, Structures, Spawn / Despawn, 20 Hz Snapshot, Event, Notice, Refused; VERSION checked at Hello), net/Transport.h (reliable and unreliable channels; an in-process loopback with adjustable lag, jitter and loss). server/ServerHost.h serves a GameSession: joins (refuses a wrong version, a name in use, a full server), tick-stamped input queues, events, voxel edits (WorldEditor::onVoxel), modified columns sent whole as players come near, structures resent on change, snapshots of bodies within 220 voxels, players saved by name in <world>/players/. client/ClientWorld.h is a player's copy: builds the same generator from the settings, generates every column the seed makes and waits for the modified ones, applies edits, mirrors structures, interpolates other bodies 100 ms behind (smooth through 25% loss), predicts your own movement and corrects it from the server's word. Lag compensation: BodyPoses keeps 0.5 s of skeletons; a remote player's swing is checked against bodies where they were on its screen (its view tick, sent with each input). tests/net_test.cpp (a server and two clients, lag and loss), hit_test (lag compensation)
- Server split, phase 3 (playing together, first part): ENet (UDP) under the same transport (net/EnetTransport.h / .cpp; fetched by CMake). VoxelRPG-Server listens on its port and serves players; server.toml gets starter_kit (what a new player starts with). The game has Join Server on the main menu (address or address:port, and a name: your character on that server; remembered): it builds the same world from the server's settings and plays on a mirror of it. On a server you walk, see the other players (name, look, worn gear, what they hold, their attacks) and NPCs, fight (hits are the server's; lag compensated), and arrange your inventory and equipment (the server accepts an arrangement only if it holds exactly the items it gave you; pickups come back). The pause menu becomes Resume / Controls / Settings / Disconnect; the world keeps running behind menus; losing the server drops you to the Join page with the reason. Not on a server yet: chests, console commands (only debug, where, ping, help), the character creator. `ping` in the console. tests/net_bot (a screenless player that walks and swings: `net_bot 127.0.0.1 bot1 600`) for trying a server alone
- Spawners: a structure kind ("spawner" in structures.toml), so a spawner is a voxel model placed like any structure (dev menu → Structures → Builder's Hammer, or `place <name>`), saved with the world's structures and removed with the hammer. Its entry's spawn = { npcs = { type = weight }, max_alive, total, radius, activate, respawn, min_player_distance, home }. It sleeps until a player comes within 'activate', fills up at once, then replaces the fallen one at a time; its NPCs live around it and remember it (npcs.dat), so a reload doesn't double up. Three to start: Bandit Camp (fire ring and banner, 3 bandits), Training Post (dummies, 4 s respawn: for testing), Grave (undead). Console `spawners`; the ai overlay shows each one's radius, wake range and count
- Structures can be drawn in structures.toml (legend + layers of rows, with repeat), for any kind but trees and doors; placing a structure clears grass and flowers out of the way instead of being blocked by them
- Flat world type (worldgen/FlatGenerator.h): a level field at the Classic size (32 × 32 chunks) with no hills, water, villages or landmarks. New World options: ground block (grass, dirt, sand, red sand, gravel, stone, cobblestone, snow, moss, planks), trees, plants (grass and flowers), decor (bushes, logs, stones), each on or off, and which biome's trees, plants and decor grow. Saved as flat.* lines in world.vxrp. The base for a test world
- New World screen reworked: label beside each control, one section with only the chosen type's options, a line saying what the type is, and a preview for flat worlds (the ground block and what grows)
- Outline effects (render/OutlineFx.h, data/registry/outline.toml): a character's outline can glow or flash. Its colour goes into the edge lines, a soft halo around the figure (shown even with edge lines off), and both tones of the echo in "Lines + echo" mode. Damage taken flashes red, a blocked hit white, a guard break a longer white; an attack's wind-up glows yellow, building until its hit window opens (attacks with at least 0.3 s of wind-up: the heavies, not the quick lights). Looks are data (colour, time, strength, blinks, priority); console `outline <effect> [me|npc]`
- Weapon hits from poses: the simulation poses every nearby body each tick with the same animator and input as what is drawn (sim/BodyPoses.h, character/HumanAnim.h). A weapon hits with its voxel map: the voxels merge into a few boxes when the model loads (9 for the sword, 15 for the axe), grown by hit_margin (default 0.75 in, per .vxm), and during the attack's hit window they are swept from last tick's wrist to this tick's in quarter-voxel steps against every other body's limb boxes (one per bone, from the mesh). First contact lands, at that point, pushed the way the blade moves; walls between the chest and the contact block it. Knocked-down bodies are hit where their ragdoll lies. The axe's chops on bodies use the limb boxes too. Old reach / arc / band rule stays only for the plunge's slam, unarmed and far bodies. About 0.3 ms a tick with 10 bandits and a player
- Attack clips timed by strike marks: anim_map.toml marks where each clip's blade swings (strike = [from, to], fractions of the clip; measured from blade speed), and the clip plays so that part fills the moveset's hit window, the wind-up and recovery around it. Joint blending goes through quaternions (no limb swinging the long way round at a gimbal point)
- Debug overlay, combat layer: every posed body's limb boxes and the weapon's boxes (red while live)
- Inventory rework: 50 slots (game/Inventory.h). Hotbar of 10: slots 1 and 2 are the off-hand (keys 1 / 2 put that item in the left hand or take it out, drawn mirrored on the left wrist), slots 3–10 the right hand (keys 3–0 or the wheel); 40 pack slots. Equipment points at inventory slots: an equipped item keeps its slot and is marked E, so an axe can be in the hotbar and Weapon 1 at once. Equipment: Weapon 1 / Weapon 2 (X swaps; R draws the active one), head, torso, hands, legs, feet, back, two rings and an amulet (no ring or amulet items yet). Tools with a moveset can be equipped as weapons (the iron axe: new `axe` moveset). Old saves load: the 8-slot toolbar moves to slots 3–10, the old weapon and worn gear are equipped from pack slots
- Inventory screen (I, ui/InventoryScreen.h): placeholder window on the left for another menu, the 50 slots in the middle, equipment on the right. Drag to move or swap, right-drag for half a stack, drag onto an equipment slot to equip (or away to unequip), shift-click to equip / unequip, 1–0 over a slot to swap it into the hotbar, carried weight
- Block icons: every menu (hotbar, inventory, dev menu, build menu) draws blocks as little cubes in their own textures from the world atlas, and sprite blocks (flowers, torches, fire) as their flat picture (ui/ItemIcon.h); other items keep the coloured square with a letter until they get icons
- Animation viewer (Character → Animations): every game state as the game shows it (walk, sprint, roll, each sword attack, the axe swing …) and every clip by category, on the character being edited, with play / pause, restart, speed (0.1×–2×), loop and a time bar to scrub
- Decorations from a data file (data/registry/decorations.toml, world/Decorations.h): plants (one per 16-inch square), bushes / logs / stones, ground patches (moss, leaf litter, sulphur, lichen) and landmarks, each a recipe + blocks + density per biome
- Sprite plants: flowers, grasses, ferns, reeds and cattails drawn as crossed see-through pictures (render = "sprite" in blocks.toml), as tall as their voxel stack
- Plants are walk-through; breaking any part picks up the whole plant as an item (Survival: player inventory); plant items place the plant, snapped to its square
- Landmarks: a large weeping willow ringed by a flower meadow at every island spawn; weeping willows, standing stones, stone circles and cairns by biome
- River banks settled: a dip beside a river either fills to the river's level (a pond opening off it, a wider bend) or is built up into a sloped embankment, so no river is held up by a thin wall; lake rims slope the same way; rivers end at a lake's edge and start again at its outlet instead of running across it
- New trees from decorations.toml ([[tree]]), mixed in with the usual ones: twisted red oaks, sugar and red maples (autumn colours), willows by water; in the swamp bald cypresses (buttressed, knees, moss) and mangroves (stilt roots) standing in shallow water, and mossy swamp oaks. Choppable like the built-in trees
- The basic oak is replaced by a new-style oak (a calmer twisted oak, same height); the new trees are 1.4–1.7× their first size (scale in decorations.toml)
- Seam haze is a visible band at the edge of the voxel chunks, measured along their square, thinning again over the far terrain
- River bank walls removed: bank flattening blends out instead of stopping at a hard limit; embankments only fill shallow dips that don't touch lower water
- Volcanic quadrant reworked (same terrain, new surfaces): Karst (limestone pavement with grassy cracks, limestone towers, pines and golden birches), Canyons (red sand, terraced slopes in banded sandstone, hoodoos, junipers), Autumn uplands (new: golden birch and aspen woods, maples, leaf litter, bracken), and Ashlands moved to the ground around lava lakes (ash, cinders, jointed basalt, fumaroles, obsidian, pumice, charred snags)
- Canyons (terrain): up to three canyons planned through the volcanic quadrant's uplands, each from high ground to the sea, carrying a river. Cut ~70 voxels below the real ground with a flat floor and stepped walls (a ledge every 14 voxels), in banded limestone (red sandstone in the canyon country); walls kept out of erosion and bank flattening so they stay sheer
- Karst towers and hoodoos switched off (decorations.toml) in favour of the canyons; sandstone only on real cliffs
- Eye height slider (Settings, 4 ft 4 in to 5 ft 10 in; default raised to 5 ft 4 in)
- Volcanic rock redrawn as dark jointed basalt (no glowing streaks)
- Leaves filter the sky instead of blocking it: the light under a canopy is a dim green (per-column canopy texture), characters included
- Dev menu Decorations tab (every plant, decoration and landmark as an item); World Settings: Plants and Landmarks sliders
- Body mass (entity/BodyMass.h): every human's body split into 15 parts weighted from the look (build, height, sliders: 49 kg slim 5'4" to 112 kg sturdy 6'0"), plus worn gear on the parts it covers, the drawn weapon in the right hand (sheathed: on the back) and the held tool. Items have `weight` (kg) and `worn = head|torso|hands|legs|feet|back` in items.toml; nine test pieces of gear (cap to plate cuirass, travel pack), worn slots saved with the inventory, dev menu Gear page
- Active ragdoll (physics/Ragdoll.h) on top of the animation: 20 weighted points with voxel collision, muscles that pull each joint back to its animated angle (force-limited, so weight in the hand slows that arm) and a balance pull on the core. Hits stagger the body and it recovers in under a second; a hit over 35 vox/s (impulse / mass) knocks it down limp, it tumbles and settles, then gets back up. Heavy bodies stagger less and fall less often. Knees and elbows hinge the right way; other joints have cone limits
- Hits are queued on the body (Human::hit) and applied by physics (IPhysics::stepRagdoll); the explosion tool now pushes by impulse / mass and can knock the player down; first-person view follows the ragdoll's head
- Console: shove, knockdown, mass, wear, ragdoll [active on|off]
- tests/ragdoll_test.cpp: headless checks for the ragdoll and body mass (CMake option VOXELRPG_TESTS)
- The axe is a TOOL, not a weapon (items.toml). Held, it forces the third-person camera and is drawn in the right hand, built from voxels like the hair (character/HeldItemModel.h); carried head-down beside the leg
- Valheim-style swing (game/AxeSwing.h): left click (hold to chain), a 1 s wind-up over the right shoulder and a diagonal chop with the torso twisting, a step with the left foot, follow-through to the left hip; walking at a third of the speed meanwhile; looking down bends the chop low (for logs on the ground). The blade's edge is traced through the world each frame: the first solid voxel it passes is hit, damage = tool power × the edge's speed (35–130%), with a short hit-stop
- Felling (world/Woodcutting.h, physics/RigidVoxelBody.h): at 0 health the tree's voxels come out of its structure shape; a 2-voxel stump stays; the leaves break off as falling, fluttering particles; the wood becomes one heavy rigid body (0.6 kg a voxel) that turns over a hinge at the cut, away from the axe, then is released to land and roll; it hits bodies through the ragdoll. It stays a loose entity (no longer written back into the world): bodies, the axe and other logs collide with it (IPhysics::setLooseSolids), and it is saved with its pose (logs.dat, version 2)
- Fallen logs have health (75% of the tree's); each axe hit drops its share of the tree's wood on the ground, the last hit breaks the log up. Wood on the ground falls, settles, slides toward you and is picked up by walking over it. Logs and drops are saved (logs.dat, drops.dat)
- Right-click chopping with other tools also fells trees this way; tree wood now comes only from chopping the log
- tests/woodcut_test.cpp: the axe item and model, swing geometry and speed, blade hits on trunks and (looking down) logs, felling in all four directions, a falling log knocking a body, chopping logs into drops, pickup, save/load
- Loose objects drawn like the world (render/PropRenderer.h, shaders/prop.*): logs, wood drops and chips use the block atlas tiles and the chunk shading (face shade, baked block and sky light, canopy filtering), lit per face from where each face is and relit when a log moves
- Swords and souls-like combat (game/Combat.h, CombatMoves.h, CombatHits.h). The iron sword is drawn in the right hand, built from voxels (blade with fuller and point, crossguard, grip, pommel). Wielded from the weapon slot (Survival, R) or held in the toolbar (any mode with a body): third person, the mouse fights instead of building
  - Left click: light attack, a two-swing combo (a press once the swing is active is buffered and cuts the recovery short). Right click: heavy overhead chop, slow, knocks down, has poise against light hits once wound up
  - In the air: light lurches forward with a wide slash; heavy hangs a moment, plunges straight down and slams the ground, hitting and knocking down everyone around. One air attack per jump; an attack also breaks the double-jump / air-dodge hang
  - Q held: guard. Blocks 90% from the front for stamina; out of stamina the guard breaks (stagger, half damage)
  - Stamina (bar under health): attacks, rolls, backsteps and air dodges cost it; it comes back after a short pause, slower while guarding; infinite in Test Play
  - Committed attacks: a wind-up, an active window, recovery; only a dodge late in the recovery cancels one. Rolls, backsteps and air dodges have i-frames
  - Hits sweep the swing's arc over the active window, in reach and height, need a clear line (no solid voxel between), land once per swing, pause the attacker briefly (hit-stop) and knock the target's ragdoll (stagger or knockdown)
  - Any Human uses the same moveset through HumanIntent (attackLight / attackHeavy / guard): physics runs it for the player and enemies alike, and every attack is checked against every body
- Enemies (game/Npcs.h): NPCs are Humans with a brain filling their intent, random looks (Appearance::random), their own ragdoll and a sword. Swordsman: walks up, circles, attacks (light combos, heavies), guards, rolls out of the way of attacks. Dummy: stands and takes hits (heals after 4 s). Health bars over their heads; the dead go limp, stay down and vanish after 20 s. Bodies push each other apart instead of passing through
- Player death (Survival): "YOU DIED", back at the spawn point after 3 s. Test Play: hits land, health doesn't drop
- Console: spawn, despawn, heal (see below for the newer ones)
- Simulation split (sim/Simulation.h): the game state and fixed tick with no graphics; players' intents go in like network input; entities by id; events out. tests/sim_test.cpp
- Debug overlay (F3 / `debug`): bodies, ragdoll, combat arcs, labels, props, sight lines, chunk borders, NPC brains (state, territory, sight cones, paths, breadcrumbs, encounter slots and attack tokens) and a text panel
- Weapons from data: movesets.toml (attacks per slot), weapon weight scales speed / stamina / poise, held models as voxel files (data/models/held/*.vxm); F6 reloads them
- Poise for every body (flinch while it holds; stagger or knockdown when it breaks; hyper armour); the axe hits bodies too
- Double jump off by default (an ability flag per body)
- NPCs from data: types (npcs.toml), looks (data/characters/presets.toml), factions with per-player reputation (factions.toml); brain states as plug-ins (idle, unavailable, patrol, alert, combat, search, return, flee, dead) driven by events from senses (sight, hearing of footsteps / fights / battle cries, damage, ally deaths, menus); territories and leashes; battle cries that pass on your last breadcrumb; trackers that follow your trail
- Pathfinding (npc/Pathfinder.h): A* over standing spots with steps, jumps and drops; path following with stuck detection
- Encounters (npc/Encounters.h): open on the first NPC to fight a player, merge when they share enemies, close when the enemies are gone or the players are dead / got away; slots around each target (front, rear flank, …) by type preference with a stable front; at most 2 attackers at once (attack tokens); breadcrumbs every second; start banner and end review (XP shared, loot placeholder)
- Resource pack 'jrpg' (the main pack now): new JRPG face sheets on the Dark Medieval textures and UI
- NPC saving (npcs.dat) and distance tiers (full / lite / frozen; frozen over unloaded ground)
- Talking: E on an NPC opens a placeholder menu (its 'unavailable' state); protected or interrupted when attacked
- Console: spawn <type> [count] [distance], smite [radius], rep [faction] [value], debug [layer] [on|off]
- tests/npc_test.cpp: types, sight / alert / battle cry, hearing, factions and reputation, menus, search and leash, pathfinding, encounters (slots, tokens, merge, review, escape, tracking), saving and tiers
- tests/combat_test.cpp: costs, combo, reach and arc, heavy knockdown, poise, guard and guard break, roll i-frames, stamina, air lurch and plunge slam, death, line of sight, the enemy brain using the same moves

## Earlier: lighting
- Baked light layer, separate from chunk data: 2×2×2-voxel cells, RGB at 16 levels per channel plus a sky channel, one 3D texture per section (uniform sections share a 1³ texture)
- Light blocks registry: `light = [r,g,b]` and `light_pass` in blocks.toml. New blocks: lantern, 8 coloured lamps, glow mushroom, candle; torch, fire and lava carry colours
- 20-minute day/night (`/time day|noon|dusk|night|midnight|dawn|0-24|freeze|run|length <min>`), saved with the world
- Sky dome with sun, moon, stars; warm dusk; blue moonlight; caves fall to near black at night
- Thin distance fog that follows the sky colour, plus a haze band at the voxel / far-terrain seam
- Glowing blocks draw fullbright and cut through haze; remembered lights show as points across the island at night
- Low-res chunk summaries (the first item below) feed the far terrain, so edits show in the distance

