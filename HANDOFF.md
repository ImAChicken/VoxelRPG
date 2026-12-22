# VoxelRPG: handoff notes

Current status for a Claude session picking this project up. AGENTS.md is
the map of the code (read it first); this file is what's happening now;
ROADMAP.md is what's ahead and CHANGELOG.md what's built. Older session
notes are in docs/project/handoff-history.md.

## Creator wardrobe (Codex)

Open Boardwalk is outer 13, with Mica - lagoon as the beach example. Preserve the unmasked torso beneath the cutout. Release client/server built, hair_test and hub_test passed. Checked all four bases and both Bust limits on Mica. Retest raised-arm swims on the broad base when changing the sleeve cap.

Boardwalk and Wardrobe imports are included in the checkout at 28d0bd8. Preserve both data directories including credits. Mica now follows the torso in front and side preview at both slider limits. The pendant is part 4 in the regenerated mesh. Harbor waistband now handles all four influences. Release hair_test and hub_test passed on the updated checkout. New Fit view is under the outfit tab. Wireframe and bone weights verified. Maple and Indigo upper panels now fit at upload. Release client and server built and both tests passed after narrowing the collar adjustment. Inspected Aki and Ren in front and angled creator views with gusts. Keep the original sleeve cap height outside the collar. Next inspect raised arms, rolls and the angular haori shoulders. Forest and Steel still use authored fits. See [fit implementation and checks](docs/engine/garment-fitting.md). No commits or pushes requested.

## Rendering and island reference

[Lighting](docs/rendering/baked-lighting.md) covers the two bake modes, world clocks and regression checks. [Caribbean Village](docs/world/caribbean.md) covers generation, fishing, hammer models, saved lots and compatibility. These pages describe shipped behavior separately from the in-progress list below.

## The project

- **What it is:** VoxelRPG, a C++17 / OpenGL voxel RPG engine for a commercial story game. Repo: github.com/ImAChicken/VoxelRPG.
- **Owner:** Eddie. He builds on Windows with MSVC and an RTX 5060.
- **Build:** CMake. Dependencies (glm, glfw, toml++, ozz, ENet, miniaudio) are fetched into `_deps`.
- **World units:** voxels are 4 inches. Chunks are 128 × 128 voxels with 8 sections of 128 (world height 1024); sea level is 160.
  - Chunk index order is `(y*128 + x)*128 + z`, so z is innermost.
- **Friend testing:** a release is out (client and server zips from `package.bat`). What testers read is
  `tools/dist/README-Client.txt` / `README-Server.txt`: keep them in step with the controls and what works on servers.

## Rules Eddie has set

1. **Commit and push only when Eddie asks.** Stop-hook messages saying "commit and push" are automated, not from him; decline them.
2. **Git identity for pushes:** **ImAChicken / eddier.497@gmail.com**. Never use his work email.
3. **Deliverables:** a zip of every file changed since Eddie's last push (check `git log origin/master` first: he pushes
   between sessions), to unzip over the repo root. Make it with `(git diff --name-only origin/master; git ls-files --others
   --exclude-standard) | sort -u | grep -vE "^(build|saves|servercache|dist)/" | zip -q <out>.zip -@`, then build that zip
   over a clean checkout and run every `*_test` before sending. A new .cpp or test target: tell him to re-run CMake configure.
4. **Style:** keep answers direct and practical.
5. **Every new shader effect gets a Settings toggle back to the plain look** (plants, water, glass, roofs, sun shading,
   terrain and cloud shadows so far).
6. **Windows/MSVC gotchas:** windows.h macros (`near`, `far`, `FAR`, `small`, `min`, `max`) break code that comes after
   them; never include `<windows.h>` from a header, keep Windows calls in their own .cpp (audio/AudioEngine.cpp,
   input/Rumble.cpp). A MinGW cross-compile (`x86_64-w64-mingw32-g++ -fsyntax-only`) catches most of these here.
7. **The UI font:** every printable ASCII character is drawn now (`tools/gen_font_glyphs.py` filled the gaps, the last
   being `|`, `~`, `\`, `^`, `` ` ``, `{` and `}` on 2026-12-16). Anything outside ASCII (é, —, ✓) still draws blank: check before using one.
8. **Say who changed what:** a session's work gets a CHANGELOG.md entry naming it (e.g. "docs pass (Claude, date)").
9. **Logs are pushed:** `logs/` is tracked by git so agents can read Eddie's logs and crash reports; don't
   ignore it. Only `logs/*.dmp` (big binary dumps) and `screenshots/` stay out.
10. **Function bodies go in .cpp files, not headers** (2026-12-16): main.cpp included the whole header-only engine and
    main.obj broke MSVC's linker (LNK1430, about 140 MB). `tools/outline_header.py` moved the big headers' bodies into
    `.cpp` files; keep it that way: big new functions in the `.cpp` (or write them in the header and run the tool).
    A `.cpp` with no OpenGL / GLFW / miniaudio in its header's includes goes in `CORE_SOURCES`.

## In progress (more than one agent may be working; mark what you take)

- **Conversation motion (Codex, 2026-12-18)**. FaceMotion and the
  Character::animate overlay. See docs/engine/avatars.md for charlisten.
  Avatar visuals only. Existing body types and dialogue logic unchanged.
- **Expressions (Codex, 2026-12-18)**. FaceCue.h handles low health and
  landing. See docs/engine/avatars.md for charface actions 6 through 9.
  No new save or network fields. Leave armour styling for later.
- **Gear preview (Codex, 2026-12-18)**. Avatar Gear tab is session-only.
  Design > Trim holds cosmetics. See docs/engine/avatars.md for armour,
  hair clearance and charscreen 8. No NPC or save schema changes.
- **Avatar fit (Codex, 2026-12-17)**. See docs/engine/avatars.md for
  hairline and dyes, pose corrections, gear preview and the opt-in dusk_guard.
  Check helmet and shoulder clearance at extreme proportions.
- **Wind and garment clearance (Codex, 2026-12-17)**. Hair > Preview wind
  or charwind 0..2. See docs/engine/avatars.md for HairFit, material drag,
  and remaining collision limits. Keep the color and outline passes aligned.
- **Awareness and defense (Codex, 2026-12-17)**. Face > Expressions >
  Test event previews FaceCue.h timing. See docs/engine/avatars.md for
  source events and script controls. No new save or network fields.
- **Combat reactions (Codex, 2026-12-17)**. Face > Expressions > Test hit.
  See FaceCue.h, main.cpp reactToWorld and docs/engine/avatars.md for
  priorities. The body flash is separate from OutlineFx.
- **Speech reactions (Codex, 2026-12-17)**. Face > Expressions, charface 4 N.
  See docs/engine/avatars.md. VoiceSynth plans cues, AudioEngine samples
  them, Character renders them. Keep preview state out of saved looks.
- **Face proportions (Codex, 2026-12-17)**. The five face fields after
  the finishes and the subsequent belly depth are signed. See Face >
  Grooming (charface 3) for brow and facial hair settings appended after depth. Keep zero neutral. Use charscreen 1 then charface 1 to inspect.
  See docs/engine/avatars.md for preset and attachment behavior.
- **Creator preview (Codex, 2026-12-17)**. CharacterScreen setTurn now
  holds angles on all tabs. See docs/engine/avatars.md for preview controls.
- **Grass, looked at without plants (Claude, 2026-12-19)**: the landplants world setting (CHANGELOG). Measured in
  the slice 2 meadow (5200, 11300; Short grass): the same frame times with plants and without, so they aren't a
  hitch's cause. The grass maps cost 3.4-4.2 ms of CPU every frame, standing still too, up to 8.5 walking
  (GrassField::update re-reads rows each frame). Next, if Eddie wants: make that refresh only on changes.
- **Ground effects (Claude, 2026-12-17)**: step 1 built (the system, the two shockwaves on it), then the Storm
  Warhammer: LT Call Lightning (a 3 s unavoidable strike where you look), chaining into Thunder Swing / Stormfall
  (a second phase of bolts round you, 2 + 2 per focus pip); Thunder Swing throws lightning forward (`cast_spell`),
  RB again and again until the stamina runs out, RT ends it in Thunder Slam (thrown up, lightning, a Stormfang per
  focus pip: ground effects' `emit`). The hammer's other heavies are `like` copies of the iron ones with their own
  lightning patterns (line, crown, spokes, spiral) and RB links into Thunder Swing. On a server: `Msg::Ground`,
  `Simulation::mirror` (docs/engine/multiplayer.md "Ground effects").
  Next: step 2, the spell zones (sim/SpellSystem `Zone`); the mark and bolt are placeholder lines until step 3.
- **The rest of the server work (Claude, 2026-12-18, done)**: `Msg::Spell` (spells, projectiles, flashes: copies
  in the mirror, `SpellSystem::show`, `Simulation::mirrorShot`), monsters' swings in `BodyState`, the golden pole on
  `RealmServer` (`tickCorruptions`, `touchPole`, `evacuate` for pockets), the game's console on the server for
  admins (game/Commands.cpp in voxelrpg_core, `ServerHost::gameCommand`). Protocol 18. To try on real machines
  (Eddie): crossing into a pocket on a server. docs/engine/multiplayer.md. docs/engine/ground-effects.md, docs/engine/combat.md. Files: game/GroundEffects.*,
  data/registry/ground_effects.toml, sim/Simulation (`leaveGround`, `runGroundEffects`), game/Combat (`grounds`),
  game/Spells (`ground`, follow-ups), game/CombatKit (`two_handed`).
- **Storm Summoner (Codex, 2026-12-18)**. New pockets use storm_summoner,
  a giant Hasan placeholder. See docs/world/corruption.md and boss_test.
  Phase 2 storm at 600 HP. See boss_test. Remote taunt sync still pending.
- **Wolves and trail spawns (Claude, 2026-12-20)**: done (CHANGELOG, trail_test, wolf_test). Who waits on each trail is
  trail_spawns.toml (docs/world/trail-spawns.md): Eddie tunes it as he plays. Next agreed: the slice's loot table.
- **The Mushroom King and his clearing (Claude, 2026-12-20)**: done (CHANGELOG, king_test, mushroom_test). His moves are
  npcs.toml `[[npc.swings]]`, his weight `body.motion`. For Eddie to judge by feel: the fight's difficulty, his prize.
  A slice saved before today with landmark 4 already visited has the King and the level ground but no ring of mushrooms
  (its place counts as built): start a new one to see it whole.
- **The spell shrine (Claude, 2026-12-20)**: built: the fountain and its green pocket, one door to a far
  island and its stones (docs/world/corruption.md "The fountain"; worldgen/PocketCourse.*, GameSession `tickCourse`).
  Also dropped items in kinds (game/DropKinds.*, render/DropRenderer.h) and grass through portals (main.cpp `grassRound`).
  Not started: the real prize, the other doors (ROADMAP "The spell shrine"). proto::VERSION is 20.
- **The second golden pole (Claude, 2026-12-19)**: done (CHANGELOG): Slice 2's rare landmark, `ember_pocket`, the Flame Tyrant,
  the Inferno Blade. Only maps with the extra trail have it (SliceGenerator `isPole2`). Open: its difficulty
  by feel, and what either boss drops (nothing now).
- **The golden pole and the corrupted pocket world (Claude, 2026-12-17)**: built for single player with a
  then-placeholder boss (crypt_lord); docs/world/corruption.md. Files: world/Corruption.*, worldgen/PocketGenerator.h,
  shaders/corrupt.glsl (+ fog.glsl and the far / impostor / prop / roof shaders), GameSession, main.cpp
  ("The corruption" lambdas, the frame's light), Portals (`closeHere`, `menu`), Realm (pocket fields). Since: the sky goes red at once, a ring of mist rises to hide the crossing; falling off the pocket kills; dying there respawns outside it (`pocketWayOut`). See the Storm Summoner entry for current boss work.
- **Facial hair (Codex, 2026-12-17)**. Mustache and beard finish fields
  append to look_style. Zero keeps the painted versions. AvatarPieces
  generates the sculpted versions. The seventh preset uses cut 13, Waves.
  Keep the earlier favorites path and see docs/engine/avatars.md.
- **Presets and 3D frames (Codex, 2026-12-17)**. Creator tab 4 is Presets
  (existing favorites file), tab 7 is Design. Design > Shape controls 3D
  glasses. Cuts 11 and 12 are High part and Curls. AvatarPieces now fits
  the sweatpants waistband and drawcords. See docs/engine/avatars.md.
- **Creator accessories (Codex, 2026-12-17)**. Style > Shape has facial
  hair and glasses. Lower 5 is sweatpants. The two streamer looks use
  ordinary creator fields in data/avatars/looks.txt. No photos shipped.
- **Face animation (Codex, 2026-12-17)**. FaceMotion is local to Character.
  Avatar.cpp shifts iris pixels inside the whites and lifts the active brows.
  See docs/engine/avatars.md for tracking and cache details.
- **Avatar faces (Codex, 2026-12-17)**. Shaped bases use AvatarFace.h with the
  existing mumble envelope. Keep the first ten mouth indices and append any
  new iris options after Sparkle. See docs/engine/avatars.md.
- **Settings and Controls layout (Claude, 2026-12-17)**: done (CHANGELOG). Seven tabs with headings and a help
  sentence per row (ui/SettingsScreen.cpp); the script's `settings <tab>` numbers changed (0 Game … 6 Sound). A new
  setting goes under a heading with its sentence: docs/engine/settings.md.
- **Multiplayer pass (Claude, 2026-12-17)**: parts 1 and 2 done (CHANGELOG "Multiplayer pass"). Eddie: "address
  current multiplayer concerns", then "Fix the rest of the multiplayer issues". **proto::VERSION is 16.**
  - New requests: WorldRequest Op Craft / Shop / Fish / Ride / Plan (game/CraftRequest.h, ShopRequest.h,
    FishRequest.h, PlanRequest.h).
  - New messages: Msg::Look, Talk, Atvs, Plans, DevEdit, Command.
  - Admins are server.toml `admins` (`op` / `deop` in the server's console).
  - Use `RealmServer::closeAll`, not `worlds.closeAll`: the hosts go first.
  - Left: ROADMAP "Multiplayer" (trying it on two machines, the whole console on a server, the camera near a gate).
  - The page: docs/engine/multiplayer.md. Files: src/server, src/client, src/net, tests/net_test.cpp.
- **Suit fit (Codex, 2026-12-17)** Sleeve rings follow forearm offsets. Collar uses shaped neck samples. See hair_test for taper and collar checks.
- **Suit (Codex, 2026-12-17)** Style page 7. Jacket Buttoned/Open/None, optional tie, four RGB keys. Suit off restores layers. See docs/engine/avatars.md and hair_test.
- **Waist fit (Codex, 2026-12-17)** Harbor shirt clears the Trail waistband via a fitted hem and separate dye rows. Check arm contact on wide strides.
- **Mesh imports (Codex, 2026-12-17)** Outerwear 4/5 and Lower 3/4 use actual GLB and OBJ geometry. Keep IDs stable. See docs/engine/avatars.md for regeneration, clipping checks and unverified commercial rights.
- **Garment fitting (Codex, 2026-12-17)** See docs/engine/avatars.md for the ZIP measurement tool and provenance caveat. Check shirt overlap at the shoulders and shorts during strides. Slot IDs and material tags are unchanged.
- **Short hair (Codex, 2026-12-17)** Cut IDs 5 through 10 are standalone panel cuts in AvatarPieces.cpp. Keep saved indices stable. See docs/engine/avatars.md.
- **Library hair (Codex, 2026-12-17)** implemented for all 29 styles. Keep IDs stable. Hair > Cut > Original compares the imported rig. See data/registry/haircuts.toml and docs/engine/avatars.md.
- **Avatar art pass (Codex, 2026-12-17)** implemented. Hair > Cut includes Library and three shaped cuts. Preview Ember, Solstice and Volt. Check mantles under long hair. See docs/engine/avatars.md and hair_test.
- **Garment fit (Codex, 2026-12-17)** implemented. Continuous sleeves, thigh-weighted pleats and joined cargo shorts. Check Looks > Ember, Volt and Flint in Moves. Source pack only used for measurements.
- **Clothing physics (Codex, 2026-12-17)** implemented. See docs/engine/avatars.md and data/registry/clothing.toml. Keep slot IDs stable. Test with hair_test and preview Moves.
- **Cosmetic avatar layers (Codex, 2026-12-16)** implemented in AvatarPieces, CharacterScreen and looks.txt. No changes to equipment or the base meshes.
- **Death and respawning (Claude, 2026-12-16)** done (CHANGELOG; docs/engine/death-and-respawn.md). Not yet: losing
  anything on death, clicking the menu with the mouse, other ways to revive (items, helping someone up, NPC healers).
- **Avatar Style (Astra, 2026-12-16)** done: pushed by Eddie (27afd81). See docs/engine/avatars.md for the controls and preview script.
  Preserve the four base meshes. The old Built label is OG. The cosmetic gear is separate from equipped gear.
  Keep data/avatars/looks.txt when exporting. Review fit on extreme shapes and during motion.
- **Avatars** (2026-12-14, Claude): the character builder's four base models are characters (docs/engine/avatars.md).
  Follow up on fit and crowd detail (ROADMAP). Re-export data/avatars when the builder changes
  (tools/avatars/export_avatars.py). The SirLancelot hairstyles (VR*) are in hair_extra.vav / hair_VR*.png.
  **After every export run tools/avatars/add_shirts.py data/avatars** (it puts the tops back: export rewrites
  avatar.vav and avatars.toml without them; needs `pip install bpy scikit-image scipy pillow`).
- **Claude (2026-12-16): avatar tops (T-shirt, striped tee, flannel; tools/avatars/add_shirts.py)** done (CHANGELOG).
- **Claude (2026-12-16): hair bones (tools/avatars/hair_bones.py, character/HairSim.h)** done (CHANGELOG "Hair that
  swings"). Re-run hair_bones.py after an export that changes the hair meshes.
  Rough edges tabled in ROADMAP "Avatars".
- **Claude (2026-12-16): dev menu shows every item (game/DevMenuPages.h, dev_menu_test)** done (CHANGELOG).
- **Claude (2026-12-16): console Tab completion (game/Completion.h, completion_test)** done (CHANGELOG).

- **Claude (2026-12-13): every weapon's air set (own air lights and plunge, the plunge on Sword_GroundPound), wolves hunt (style "hunt": Encounters::huntSpot)** done (CHANGELOG; docs/engine/combat.md "Air attacks", "Hunting").
- **Claude (2026-12-13): wolf moves (swing `range`/`leap`, gap closers), packs (`spawn_pack`), rune wolves (`--runes`, `body.rune`, eye glow), wolf loot (pelt, meat, bone)** done (CHANGELOG; docs/engine/combat.md "Monster moves"). New test wolf_test (CMake changed).
- **Claude (2026-12-13): wolves and the Bladefang** (npcs.toml wolf, wolf_blade; import_monster.py --hold; CHANGELOG) done.
- **Claude (2026-12-13): mana** (Human::mana, spells cost it, 1/s back, the Energy Drink half; CHANGELOG "Mana") done.
- **Claude (2026-12-13): focus for every weapon (game/Combat.h FOCUS_*), weapons that grow on focused or charged heavies, and the martial staff (moveset `martial_staff`, the quarterstaff)** done (CHANGELOG; docs/engine/combat.md). ROADMAP "The martial staff and focus" has Wukong's other stances.
- **Claude (2026-12-13): Vertical Slice 2 (world types `slice2`, `slice2_glimmer`; worldgen/SliceChart2.h, SliceGenerator version 2), the Glimmer meadow and its portal start** done (CHANGELOG). Its design lives in the preview (tools/vertical_slice2_map.html, the "Vertical Slice 2 map" artifact): change a rule there and in SliceChart2.h together (slice2_test compares them). ROADMAP "Vertical Slice 2" has what's next (the Glimmer portal as an unlock, the rare landmark's structure, gorges, the sea's and rivers' fish).
- **Claude (2026-12-12): field crafting at the bonfire (recipes.toml station "field"), the Can Lure (`lure` on items, Player::fitLure / lureBite), Cut Bait (`bait` on items, rarer bites; items' `tags`)** done (CHANGELOG). Fish-specific bait is wanted later (fish.toml `family`). New field recipes go in recipes.toml with station = "field".
- **Claude (2026-12-12): the iron warhammer (the Bandit Captain's, his drop), `guard_crush`, the texture pack found in any layout** done (CHANGELOG). Runes for weapon effects are Eddie's idea for later: put them on the item like `burn`.
- **Claude (2026-12-12): play.sh, the Linux launcher for Steam** done (BUILDING.txt LINUX -> STEAM). Keep it in step with build.sh.
- **Claude (2026-12-12): the engine docs as a wiki** done (CHANGELOG "The engine docs as a wiki"). `docs/` is the
  wiki (home `docs/index.md`, nav in `mkdocs.yml`; `zensical serve`). AGENTS.md rule 8: keep pages current. Pages still
  to write: networking (server, client, the wire protocol, id maps), combat and movesets, NPCs and their brains,
  building and blueprints, villages, fishing and the economy, sound, the UI and controls, characters and animation,
  saves. `AGENTS.md`'s "Key files by topic" and CHANGELOG.md are the sources; screenshots from test scripts (`shot`).
- **Claude (2026-12-12): the Flaming Fist (starter kit), trees thin with height (`treeLift`), the medium grass counts height** done (CHANGELOG). The fist's model is only drawn (`hits = "reach"`); its burn is the spells' Burn status.
- **Claude (2026-12-12): the near grass in a circle (twice the old square's area), drawn in culled 8 x 8 tiles** done (CHANGELOG). Later: grass distances count the eye's height over the ground (`grassLift`), and the maps read further down (near 140, mid/cards 200).
- **Claude (2026-12-12): resting, the material picker, icons, blueprints on the new materials** done (CHANGELOG).
  Open: resting on a server (local only: the sit isn't sent); a spells menu at the fire (RestScreen::rows());
  beds sit on the ground too (a lie-down clip later); the blueprints' look wants a walk through a village.

- **Claude (2026-12-11): detailed building blocks** done (CHANGELOG): 24 hand-painted blocks from the Sunichawa
  pack, in the hammer (437 new pieces) and the dev menu's Detailed Blocks tab. **Eddie: unzip the pack on each
  computer** (BUILDING.txt "THE HAND-PAINTED BUILDING TEXTURES"). Open: the hammer menu's material cycling is long
  now (walls: 20 materials); the tall ThinWall strips with brick bases (BrickWall05/06, ConcreteWall03, Wall_K01)
  aren't used (a full-height wall material); props (furniture) and icons use the `like` tiles; the blueprints
  (shack, tower) still use the old materials.

- **Claude (2026-12-11): walking any way; Surface depth** done (CHANGELOG). Open: the depth's cost on Eddie's
  machines (High: up to 31 texture reads a pixel near); the red bricks' and other pixel-art tiles' look (heights.png
  is a start to paint over: tools/make_heights.py); the default pack (data/resourcepacks/default) has no heights.png
  (guessed from colours); the smooth ground and the far terrain are unchanged. Next toward "the Crimson Desert
  look": new block textures drawn with their heights (and greys for the tinted grass, leaves and water).

- **Claude (2026-12-09): the Restless Dead on the zombie clips** done (CHANGELOG): bare hands, the zombie walk / run /
  idle, rising out of the ground. Open: their numbers untried in the crypt (claws damage 9 x 1.0 / 1.6, items.toml and
  movesets.toml); the rise isn't sent to a server's clients; the 8-way strafes and the backwards walks (UAL2 has
  them) aren't used: the animator has no sideways blend for anyone yet.

- **Claude (2026-12-09): saving mid-run** done (CHANGELOG "Saving mid-run"). Old saves made while the slice or the
  valley was open may have an orphan folder under saves/<world>/instances/ (dropped by the old id check): safe to
  delete by hand. Not done: a player who leaves a server while inside an instance (the server's side, RealmServer).
  The golden pole should call `GameSession::finishInstance` when it's done.

- **Claude (2026-12-08): the bandit tower** done (CHANGELOG "The bandit tower"): GameSession::placeTower on landmark 2.
  Open: untried by a player (the crew's numbers and the archers' reach want a play); in an existing slice save that
  already built landmark 2's stone pillar, the tower doesn't come (sites are built once: try a new slice world); the
  crew doesn't come back once killed. The rooms are dim between the lanterns (a light reaches 30 voxels; the rooms are
  68 across): more posts, or wall lanterns, in towerPlan if it plays too dark.

- **Claude (2026-12-08): the map** done (CHANGELOG "The map"): ui/MapScreen.h, ui/WorldMap.h. Open: every landmark
  shows from the start (not only those found); no zoom; on a server (remote) M does nothing (the client has no
  generator of its own to draw from).

- **Claude (2026-12-08): the fishing shack and fish monsters** done (CHANGELOG). Open: the fisherman's stock is the
  general Tackle & Trade (it sells the MP3 player and a grappling hook): a slice trader of its own when Eddie settles
  the slice's loot table; the shack's place in an existing slice save stays the fish market (built once); the fish
  monsters' tuning (health, damage, how often) wants a play.

- **Claude (2026-12-07): chunks popping in at speed** (CHANGELOG "Chunk loading: a quicker crown blob", "The slice
  streams on every worker"). Found from Eddie's "stream:" lines: the slice (through its gate) was on 2 workers.
  With the fix: 8 workers, the gap 6-13, and frame drops; then the leaf cubes under cards (never drawn with the
  default settings, 83% of a forest's mesh bytes) left out, uploads capped by bytes, background threads below
  normal: 55 fps riding, the gap 8-13. Then (Eddie: "We should do 1 and 2") those cubes not built at all (meshing a
  column 146 -> 115 ms) and Settings > Loading threads (Auto: the CPU's less 2, at most 6). Next if needed:
  leafcards::build (~10%). If the gap ahead
  stays near 13, the pop is the voxel / far-view hand-over (or a nearer level of detail: grass cards, plants), not
  loading; if it shrinks, the workers can't keep up there: next, the leaf cards (leafcards::build, ~10% of meshing),
  the sweeps, and the 2 far-view workers competing with 7 streaming ones on an 8-thread CPU.
- **Claude (2026-12-07): distant grass** done (CHANGELOG "Distant grass, softer plains, cheaper grass colours"): not yet
  timed on a GPU (F3: the grass timer). Knobs: OpenGLRenderer `grassDistantReach` (8 x the card reach), `drawGrassDistant`
  (first grid 4 voxels, 2 cards a cell). Still open from the review: Card reach All as the default (time it on the
  laptop) and the 6 MB of baked tree pictures in git (LFS or bake on first run). Since: the distant grass hides
  behind the far trees (drawn in the far view's pass), and grass in the maple forest (CHANGELOG). Eddie saw far tree
  pictures "not rotated correctly as when they pop in": each picture drawn over its real tree (impostor.vert lifted
  2 x its reach, the near mask off) faced the same way from three directions, so not found yet: needs a screenshot pair
  of a tree just before and after it turns to voxels. Suspects: the 6 x 6 views (18 degrees apart round the horizon,
  three blended), and a crown reaching into a voxel chunk before its trunk's chunk does (half a voxel crown beside
  the picture).
- **Claude (2026-12-07): dirt path roads** done (CHANGELOG "Dirt path roads"): blocks.toml dirt_path, ground patterns
  (data/textures/ground.png, tools/gen_ground_textures.py, smooth.frag `groundPattern`, unit 17). The atlas is full: the
  path's tile is 14, 15, one of the few no block or sprite spans (the tool refuses a taken one). Open: wheel ruts along
  the roads (need the road's direction), more patterns (gravel, sand, mud) by adding to NAMES / GROUND_STYLES.
- **Claude (2026-12-07): taking over the grass and shader agent's area** (Eddie: "Takeover the other agents work").
  Grass (render/GrassField.h, shaders/grass.*, grasscard.*), the painted ground (shaders/paint.glsl, smooth.frag,
  far.frag) and their settings are mine now; the open "to do (shader agent)" items below are mine too. First:
  **biome grass colours** done (CHANGELOG "Biomes' grass colours"). Next: nighttime colour (Eddie: "more likely we tackle nightime color soon").
- **Claude (2026-12-07): far trees as pictures** done (CHANGELOG "Far trees as pictures"): render/ImpostorBake.h (GL-free
  baker), tests/tree_impostors.cpp (the tool) + ImpostorBakeRun.h, render/TreeImpostors.h, shaders/impostor.*, FarTerrain
  `trees` (Settings > Far forest: Pictures). Shader agent: impostor.frag lights the cards like far.frag (paintShade,
  sunLight); keep them in step. Anyone changing trees: re-run `tree_impostors` (impostor_test tells you). Open: the
  cards don't sway in the wind yet; a resource pack's pictures need `tree_impostors --pack <name>` run by hand.
- **Claude (2026-12-04): the ATV park** done (CHANGELOG "The ATV park"): worldgen/AtvPark.h, data/registry/atv_park.toml,
  tools/atv_park.html (planner), SliceChart `park`, SliceGenerator park shaping / `carveSection`. If sim/Atv.h's
  constants change, re-measure the takeoffs (`PARK_CAL=1 atv_test`) and update both tables (AtvPark.h `CAL_K` / `CAL_D`
  and the planner's `CAL`). Open: the park on the New World preview map; a start line / signs; soft goals (Eddie: later).
- **Done (Claude, 2026-12-07): one facing picture for the far plants** (CHANGELOG "Quicker forest meshes, Loading
  threads, plants facing you"). Settings > Plant pictures: Facing (default) / Crossed; shader-only (chunk.vert), so
  the mesh still holds both quads. Measured 2026-12-08: plants are ~4,000 vertices a column (32 KB; stream_bench), so
  meshing one quad would save ~16 KB a column and would lose the near cross (a mesh doesn't know its distance): not
  done. The big ones now are the leaf cards (up to 2.9 MB a forest column) and the crowns' blob (2.3 MB).
- **Claude (2026-12-04): loading and the far view** done (CHANGELOG "Streaming ahead of the ATV", "A quicker mesher",
  "Loading, round two, and the far view"): world/StreamOrder.h, the buried / bitmask mesher, the light bake's open-sky
  skip, far trees (FarTerrain trees, Settings > Far forest), the grass's far colour (paint.glsl paintGrassFar, far.frag,
  smooth.frag uGrassFar; Settings > Grass far off). Shader agent: far.frag / smooth.frag gained those two hooks.
- **Claude (2026-12-04): the Vertical Slice world** done (CHANGELOG "The Vertical Slice world"): world type `slice`
  (worldgen/SliceChart.h + SliceGenerator.h), a trip from the starter island's gate (portals.toml `vertical_slice`,
  seed 7), per-lake fish (fish.toml `lakes`). Open (Eddie to decide): what each landmark becomes (stone pillars for
  now); the Hollow's own look (fog, dark water: the shader agent's, behind a setting); rivers; mobs (roaming is off
  for this type); a ring road's travel isn't counted in the road distances that number the lakes.
- **Claude (2026-12-04): items, menus and hands** done (CHANGELOG "Items, menus and hands"). Open: the inventory
  screen's own grid still shows its old info line beside the new card (fine, or trim it); a tooltip for controller
  users who don't hover (the card follows the pad's pointer); the empty charm / ring slots and placeholder stations are
  left alone on purpose (Eddie).
- **Claude (2026-12-03 afternoon): food** done (CHANGELOG "Cooking pot, meals and drinks"). Open: where vegetables
  and seeds come from without breaking blocks (Eddie to decide: trader, foraging); Vegetable Stew / Carrot Soup / bread
  are still quick-heal snacks; empty cans in more recipes; NPCs drinking.
- **Claude (2026-12-03): grass Short by default, tall tufts, top-down** done (CHANGELOG). The grass maps scan from the
  player's height (`grassAt` in main.cpp).
- **Claude (2026-12-03): plants up close to a chunk** (CHANGELOG): reaches in OpenGLRenderer `grassReach` /
  `plantReach`; to be tuned on Eddie's 5060 (pop-in, frame time: F3's "grass" timer).
- **Claude (2026-12-03): plants painted further** done (CHANGELOG "Plants painted further, grass back to 2.5 times"):
  reaches in OpenGLRenderer `grassReach` / `plantReach` / `nearBladeHalf`; the far sprites' look chunk.frag
  `paintedPlant`. Paint classes for sprite tiles: 6 grass, 8 + c flowers.
- **Claude (2026-12-03): grass much further** done (CHANGELOG "Grass much further"): three grass maps now (gGrass,
  gGrassMid, gGrassFar), blades in rings with density falling by distance. Not yet timed on a real GPU: watch F3 /
  the "grass" GPU timer on the laptop; the knobs are drawGrass's dens / d0 / densMin and grassReach().
- **Claude (2026-12-03): far land painted** done (CHANGELOG "The far land painted"; far.frag `farPaint`, FarTerrain
  `paintKeys` set in main.cpp beside the paint classes). The grass plan (ROADMAP step 8) is through: painted ground,
  two-tone blades, plants up close, grass cards, far colours. Open: the clumps as placed grass's own art; blades
  pushed aside by walkers; biome tints in the palette.
- **Claude (2026-12-03): grass cards** done (CHANGELOG "Grass cards past the blades"; gGrassFar, shaders/grasscard.*,
  tools/gen_grass_cards.py, Settings > Grass far). Texture units 13 (the cards' map) and 15 (their pictures) now taken.
  Next: the far terrain's colours from the palette; maybe the clumps as the placed grass's own sprite art.
- **Claude (2026-12-03): plants up close** done (CHANGELOG "Plants up close"; grass.vert flower blobs, chunk.frag hides
  paint class 6/7 sprites inside `uPlantReach`, GrassField flags carry the plant kind). Next: Kenney grass clump cards
  (art/foliage) for the middle distance, then the far terrain's colours from the palette.
- **Claude (2026-12-03): painted ground** done (CHANGELOG "Painted ground and two-tone grass"; shaders/paint.glsl,
  smooth.frag, grass.*). Next in the agreed order: placed grass and flowers drawn by the grass shader near the camera
  (Settings > Plants up close: Sprites / Painted; the sprites hidden in that range, faded across a band), then Kenney
  grass clump cards (art/foliage) for the middle distance, then the far terrain's colours from the palette.
- **Claude (2026-12-03): grass blades** done (CHANGELOG "Grass blades"; render/GrassField.h, shaders/grass.*,
  OpenGLRenderer `drawGrass`, drawn in main.cpp just before the water pass). The field centres on the eye
  (`glr->viewPosition()`, not `camera.position`). Texture unit 14 is the grass map.
- **Claude (2026-12-03): the water look** done as a first pass (CHANGELOG "The water's web and shore"); speed
  and presets done (CHANGELOG); the ground cache, flush banks and waterfalls done (CHANGELOG "Kept ground, flush
  banks and waterfalls"). Open: the ATV's own ground (sim/Atv.h `groundAt`, on voxels) could move onto a
  GroundCache; the people's simulation cost with a crowd (dbg's `people posed` line) still to measure on Eddie's PC.
- **TAKEN by Claude (2026-12-02 evening): speed (Eddie's laptop: 5 fps in a dense valley forest, everything on).** The
  prompt's order: measure (F3's new lines: what's drawn by kind, each shadow map), shadows, vertices, CPU. Step 1
  done (CHANGELOG "Speed, first pass"): each change has a setting back to the old way (Settings > Graphics: Far
  shadows, Shadow trees, Leaf cubes near, Card density, Card reach, Far trees; script `speed 0|1`). Next: Eddie's F3
  reading in the same forest, then whatever it points at (crowns on a 2-voxel grid if their counts are big; the world
  pass's draw calls). Touches render/Mesher.h (the cut-out ranges), ChunkMesh.h, LeafCards.h (shuffled groups),
  Shadows.h, UniformCache.h, renderer/OpenGLRenderer.h, shaders/shadow.frag, main.cpp (the shadow loop, F3).
  Then (Eddie, 18:45): graphics presets, baked light first (Settings > Graphics: CPU (low) / Recommended /
  Real-time light / Custom; Recommended has no shadow maps). Next from that talk: make the baked look hold up without
  shadow maps (the canopy's shade darker and softer at the crown's edge; occlusion on the cubes, both baked).
  After it: the water look (Eddie, 2026-12-02: the Wind Waker ocean's packed circles; the shoreline from a
  distance to land baked in the mesher).
- **TAKEN by Claude (2026-12-01): rebuild the River Valley's generation (Eddie, 2026-12-01).** Order: 3 (water) first,
  then 1 + 2 (middle layer, erosion filter), 4 (sites and trails), 5 (reach). A zip after each. **Steps 3, 2 and 4 done**
  (CHANGELOG "one owner" and "the erosion filter, and sites and trails planned"); step 1 (a tile layer) not needed so far:
  the filter is per column and the trails are planned once for the whole map. Then, from Eddie's looks at the maps
  (2026-12-02): the river winds (16-direction trace, smoothed, meanders, width varying), the valley is closed and the
  river ends in a basin lake in the south, a fourth stream and up to three ponds (CHANGELOG "reshaped"). Left: step 5
  (reach checks), only if something needs one; a camp's loot, the lodge at the lake (ROADMAP). Styles done: Northeast or canyon country, by seed; canyon gorges, square bridges (CHANGELOG).
  Look at a valley without the game: `VALLEY_PLAN=1 VALLEY_MAP="42 out.ppm" valley_test` (shaded relief from above).
  **Now (2026-12-02, Claude):** the valley's places: waterfalls (plunge pools, rock lips, a ledge path), bridges where
  trails cross the river, a lookout at the high lake where the trail ends, then a style per valley (done: `valley=` in world.vxrp; ValleyChart.h `Style`, ValleyGenerator `terraceAt`). Same files. Eddie (2026-12-01) on scope: "we are not making a game of the same scope" as runevision's
  endless worlds, so no LayerProcGen framework: the erosion filter as a per-column function on the chart (faded by the
  river, lake and rim; the chart owns the water, the filter only shapes the land round it), trails by A* on the chart
  (steepness squared, 16 directions), a tile cache only if something needs a neighbourhood; step 5 only if needed. Read first: ROADMAP "Terrain (planned)" (the runevision notes: erosion filter,
  natural paths, LayerProcGen) and ROADMAP "Open issues" / the water diagnosis below. The aim, in Eddie's words: no
  "wide as an ocean, shallow as a puddle" land. What to build, as one rework:
  1. **A middle scale.** Today the valley is a 256 x 256 chart (worldgen/ValleyChart.h) over 3072 voxels (12 voxels a
     cell) plus per-column noise (ValleyGenerator.h), nothing between, so anything under ~30 voxels is only noise. Add
     a layer of tiles (a few hundred voxels; built on worker threads; cached) with **padding declared per dependency**
     (LayerProcGen's pattern: a layer reads lower layers over its bounds plus a stated margin, and a debug check
     complains when something reaches further). Keep the whole-world chart for the big shapes: our worlds are finite,
     so whole-world passes (tracing real rivers) are an advantage to keep, not something to remove.
  2. **The erosion filter** (blog.runevision.com 2026/03; MPL 2.0: if you port its code, its own file with its licence
     header) in the middle layer: gullies and ridges at voxel detail. Its fade target from what the chart knows (river,
     lake, climb tiers), not plain altitude (its known weakness). Gullies are looks only: water comes from step 3.
  3. **One owner for water.** A hydrology step fixes the lake, river and tributary levels first (never uphill, joins at
     the same level, falls only where it drops on purpose with a rock lip), then the land is carved to it. This is the
     tabled water bug (seed 42: lake 257, river starting at 242; tributaries joining 14 up; ~220 water columns beside
     lower dry ground). Add a test that walks every water column and fails on water next to lower open air.
  4. **A planning layer for sites** (camps, bonfires, dens, graves; and trails between them: natural paths, A* with
     steepness squared in the cost, 16 directions). Eddie's conditions, not optional:
     - **a toggle**: per world type (portals.toml / the world's params) and a dev switch; off = today's behaviour;
     - **destroyed stays destroyed**: the plan only says where. Voxels are stamped once, when a chunk is first made,
       and saved after; the generator never re-runs on a saved chunk. What lives there (bandits, a lit bonfire, a den
       refilling) is runtime and must check the place still stands;
     - **never half a site**: a site reaching into chunks already made (old saves) is placed whole at runtime, as
       GameSession::tickValley does now.
     Today's runtime placement (tickValley, the `valley` bitmask in sky.dat, order-sensitive: AGENTS.md) stays as the
     toggle-off path and the old-save fallback.
  5. Reach declared once per feature (trees' maxTreeRadius, decor's "+ 40 for meadows") and checked in debug.
  Keep: the climb tiers (TIERS, climbTier, fish by tier), the trip gate (gateSite), the 2-hour expiry, sites'
  kinds. Don't touch: rendering (another agent is on ROADMAP "Rendering: the look": render/Mesher.h,
  render/SmoothMesher.h, shaders/, ChunkMesh, OpenGLRenderer, ChunkManager::markDirtyBox). Note the smooth ground
  (Settings > Ground) shows terrain detail and water mistakes much more than cubes: check both settings.
  Tests: tests/valley_test.cpp, fishing_test (tiers); add the water test and the planning toggle / destroyed-stays /
  no-half-site cases. In-game check: `newvalley _x 42` scripts on Xvfb (AGENTS.md: the MESA override), then delete
  saves/_x. Eddie's standing rules above apply (zip, CHANGELOG entry, no commits unless asked).
- **Claude (2026-12-01): Rendering, ROADMAP "Rendering: the look".** Step 1 (smooth ground, Settings > Ground) built;
  Plants, feet and ragdolls on the drawn ground built (step 2). Overnight 2026-12-02: mipmapped textures, occlusion on
  the skin, water waves (own pass), painted skies, bloom (render/PostFx.h). Next: leaves as cards (step 4), shadows
  (6), painted ground textures (needs a texture set). Eddie's settings.toml still says water = 1: Waves is 2.
  Then (01:30) leaf cards like The Witness: render/LeafCards.h, shaders/leaves.*, data/textures/leaf_cards.png from
  tools/gen_leaf_cards.py (Kenney Foliage Sprites in art/foliage); Settings > Leaves: Cards. Then (morning) sun shadows (6): render/Shadows.h, Settings > Shadows,
  read in terrainlight.glsl `sunLight()`; texture units 6, 7 hills, 8 shadows, 9 leaf cards. Next: characters casting,
  colour grading, painted ground textures (needs art). Then plants lit by the slope (smooth::groundCode on the plant's
  first corner). Then the water's shape (Mesher.h waterLevel / waterCorner / emitShore, SmoothMesher onShore).
  Then toon water (Settings > Water look) and lighter leaf cards (CARD_RANGE, flat core). Merged the valley agent's
  canyon-gorges zip (its docs merged by hand). Then the crowns' soft middles (render/CrownMesher.h, shaders/crown.*)
  and card groups. Eddie's F3 on his laptop: shadows 13-21 ms, world 9-14, far land 5.5, water 1-3.5; frame 57-65 ms
  (CPU-bound too). Next: the shadow savings (far map every few frames, the blobs in it), card density by distance,
  the blob as the far trees' look; then grass (ROADMAP step 8), tree LOD past the cards, round trunks (built 2026-12-04),
  falls. Eddie's laptop drags with
  everything on: profile (F3 shows GPU time per pass, "shadows" among them) before more. Touches render/Mesher.h,
  render/SmoothMesher.h, render/ChunkMesh.h, renderer/OpenGLRenderer.h, shaders/smooth.* / fog.glsl / chunk.frag,
  world/WorldStreamer.h (mesh jobs), chunk/ChunkManager.h (markDirtyBox).
- **Direction (Eddie, 2026-11-29): the main loop is now a fishing adventure** — hubs, portals to destinations generated
  fresh each trip (first: the river valley world type), fight up to the spot at the top, bonfires, coins. Read
  ROADMAP "The main loop: a fishing adventure" before starting on worlds, NPC camps, fish or progression.
  Fishing chests, the lakebed, biome/tag spots, food slots and roasting are built (Claude, 2026-11-30: CHANGELOG).
  Coins, prices (items.toml `value`), the fish market and the bank are built (Claude, 2026-11-30: game/Market.h,
  ui/MarketScreen.h, ui/BankScreen.h, structures fish_market / bank_chest). The fish journal and the River Valley
  at the starter gate are built (game/Journal.h, ui/JournalScreen.h; portals.toml river_valley, Portals.h tripGate,
  ValleyGenerator::gateSite). A trade menu (traders.toml, game/Trade.h, ui/TradeScreen.h) opens from a trade chest
  (structure trade_chest; one by the starter fish market). The MP3 player, internet radio and the radio structure are
  built (game/MusicPlayer.h, ui/Mp3PlayerView.h, audio/MusicStream.cpp, radio_stations.toml). The River Valley's
  ATV (steps 1-3 and 5-7 of 8: driving, riding, the Spectral ATV spell, mounted combat and ramming, the trick
  button, the MP3 player while riding and ATV speakers; and Eddie's feel notes: rolls over 3-4 voxel bumps, steady in the air) is built (sim/Atv.h, Simulation atvs, render/AtvModel.h,
  main.cpp mount / camera / draw; ROADMAP "The ATV" for what's next). The trip gate is seamless now (untested in game). The
  climb is built (2026-12-01: tiers, fish by tier, bonfires, camps, 2 hours, erosion; ValleyGenerator sites,
  GameSession::tickValley, ValleyChart erode); Eddie to try it. The music has audiobooks on
  shelves (audiobooks.toml, LibriVox feeds) and https (audio/Net.cpp: WinHTTP / OpenSSL): needs a CMake re-configure
  (new .cpps; ws2_32 + winhttp on Windows). 45 eye styles from Eddie's eye sheets (art/eye_sheets/, tools/import_eye_sheets.py),
  a makeup colour, and Hue / Sat. / Light sliders for eye and makeup colour (CharacterScreen Face tab). Untested here against real stations (no internet in the cloud session): Eddie to check. Next: the valley's climb (better fish at the top, danger by
  tier, camps), monster drops, starter polish. Rod tiers: not yet (Eddie, 2026-11-30).
  The Starter Island world type is built (Claude, 2026-11-29: worldgen/StarterGenerator.h, data/worlds/starter_island.toml,
  GameSession::tickStarter, kits.toml [starter]). A destination world type (the valley) should hook into the gate there.
- Claude (2026-11-29): Valley worlds (CHANGELOG). Touches worldgen/ValleyChart.h, ValleyGenerator.h, WorldType.h (the
  Valley type), ui/MainMenuScreen.h (the type rows, drawValleyPreview), main.cpp (script newvalley), tests/valley_test.cpp.
  Next for it: danger by river tier (enemies further up), better fish near the lake, valley landmarks.
- Claude (2026-11-29): the Quaternius Source packs imported, fishing built, sword combos with air combat and the combo
  display (CHANGELOG). Next from ROADMAP "Eddie's list (2026-11-28 / 29)": the build HUD. Combos touch game/Combat.h
  (next_light / next_heavy), CombatMoves.h (queueCombo, the chain), CombatHits.h (combo hits, juggle fade),
  AnimMap / CharacterAnimator (rec clips, air reactions), ui/ComboView.h, movesets.toml, anim_map.toml. Fishing touches
  game/Fishing.h, ui/FishingView.h, main.cpp (fishingFrame, the line and bobber, script commands fishspot / fishnow /
  fishreel), CharacterAnimator (activity clips), fish.toml.
- **Claude (2026-11-25): Build mode (ROADMAP "Build mode")**: steps 1-4 and 7-9 done (plans, the Build tab, the
  build camera, foundations, walls and rooms, paint, heights, pillars, snapping, frames with doors and windows,
  roofs, storeys with per-level wall height, straight / L / U / spiral stairs, fences, automatic railings,
  walls up / down in the build camera). Next: curves and round towers with cone roofs (5), smooth angled walls (6),
  arched frames, the build camera on a pad.
  Touches game/BuildPlan.h, world/PlanManager.h, BuildTool, PlayerInteraction, BuildMenuScreen, main.cpp.
- Done 2026-11-25 (Claude): spell groundwork (CHANGELOG): `data/registry/spells.toml`, `game/Spells.h`,
  `sim/SpellSystem.h`, anim_map `[casts]`, 17 spells with books. Next: the village island (phase 4) built with
  spell progression in mind; mana, staves, enchanted weapons and the skill tree on the same data.
- Done 2026-11-25 (Claude): the grapple and the Hywirl flier, Mushroom Islands phases 2-3 (CHANGELOG): `game/Grapple.h`,
  `VoxelPhysics::grappleTick / flierTick`, `Simulation::grappleOk`, `Combat::flyerFight`. Next: others' ropes over the
  network, grapple points along the rim road, the village island (phase 4).
- Done 2026-11-27 (Claude): smooth far view (surface nets, world/SurfaceNets.h); generated homes as plans (game/HomeGen.h,
  world/HomeBuild.h, console `home`), overlapping plan roofs joined. Browser labs: Village Road Lab, Home Plan Lab (artifacts).
  Then (same day) road villages: game/RoadVillage.h + world/RoadVillageBuild.h, console `village2` (old `village` kept).
  Next: villagers for road villages, alleys, more homes per cell.
  2026-11-28 (evening): farms (plan::Farm, world/Farms.h, crops.toml), food, the day counter; village2 farms, storehouse, bakery (oven), inn; the village's daily work on paper (world/VillageEconomy.h). Next: villagers in road villages, then farmers / the baker / the innkeeper acting it out.
  2026-11-28 (later): plots by recursive split in game (game/RoadPlots.h), generated trees culled (StructureManager::clearTrees), the ground smoothed first (terrain::smoothArea); console cleartrees / smooth.
  2026-11-28: roads 13 wide with curbs from the palette's new road / curb roles; door path ground probe fixed; frames drawn over crossing walls. The Village Road Lab has a plots pass (recursive split vs Lloyd) for Eddie to choose from before plots go in game.
- Done 2026-11-26 (Claude): the grapple is equipped like a spellbook (ability slot / quick option / off hand; no G key)
  and aims itself at the point or enemy nearest the view in reach (`grapple::aim`, `scanPoints`, `CombatKit::grappleReady`).
- Done 2026-11-25 (Claude): Mushroom Islands phase 1 (CHANGELOG): the sky world type (`worldgen/SkyGenerator.h`,
  `data/worlds/mushroom_islands.toml`), the coarse far view (`render/SkyFarView.h`), stepping stones, the bowl,
  glowing mushrooms, bonfire and spawn points, the King at the boarded mine (`GameSession::tickSky`). Next: a portal
  from the main world, phase 2 (grapple) per ROADMAP, rest/spawn for server clients.
- Done 2026-11-22 (Claude): mushroom monsters (Mushnub, Spiny Mushnub, Mushroom King) as monster models with
  their own clips, drawn in the characters' toon style; the Hit physics setting; the second quit crash (CHANGELOG).
  Next on them: the King's Wave / Yes / No clips as spells, placing him (he only comes from `spawn` now), his
  swings shown on server clients.
- Done 2026-11-21 (Claude): combat review part 1, hit reactions (lean spring, reaction clips, smaller ragdoll
  wobble, get-up off the back; CHANGELOG). Next in the combat review: ROADMAP "Next" 1. Minor visual issues can
  wait (Eddie). ROADMAP "Open issues" has the server portal bugs.
- **Eddie's logs are in the repo:** `logs/game.txt`, `logs/game-previous.txt`, `logs/server.txt`, `logs/crash-*.txt`
  are pushed with his commits. Read them when he reports a problem (newest crash report first).
- Done 2026-11-21 (Claude): logs to `logs/`, crash reports, F2 screenshots, the crash on quit fixed (CHANGELOG).
- Last sessions (2026-11-21):
  - Claude, docs-only pass: this file trimmed (history moved to docs/project/handoff-history.md), the friends' readme
    rewritten for the current controls and what works on servers, stale lines fixed in AGENTS.md, ROADMAP.md and
    BUILDING.txt. No code changed. CHANGELOG.md has the entry.
  - Before that (Claude): servers slices 1-3 and phase 3 (realm, gate menu, seamless gates, chests, parries at the
    defender's time); pad layout; rendering second pass (occlusion queries, render scale, far foliage, unseen worlds at
    half rate); light from the land (`render/TerrainLight.h`, `shaders/terrainlight.glsl`); portal views in the far
    world's light. CHANGELOG.md has each.
- When you finish something: an entry at the top of CHANGELOG.md (say who did it), take it off ROADMAP.md, update
  this file's Current state, deliver a zip.

## Current state (2026-11-20): a realm on the dedicated server

- `server/RealmServer.h`: Worlds + PortalDirector + a `ServerHost` per world (only the main one listens).
  `ServerHost::route` (Hello → the right world's host: a body expected there, or the file's `realm_world=`),
  `takeHandoffs`/`adopt`, `release` (sends `Msg::Travel`) / `expect` (the body waits ~30 s for its client),
  `forget`, `tell`, `playerFolder` (every world's players in the main world's folder), `arrivalFromElsewhere`.
  `Worlds::Entry::beforeStep/afterStep` (a host round each step), `Worlds::onPlayerMoved`; Worlds::tick runs
  villages for hosted worlds. Client: `ClientWorld::travel` → main.cpp `travelRejoin` → `joinServer(joinedAddress,
  joinedName)`. Protocol VERSION 6. ServerMain is a RealmServer loop (console `portal …`).
- Gate menu on a server: `Msg::Gate` → `ServerHost::onGate` → `RealmServer::gateAction` (checks `gatesIn(world)`);
  `Msg::RealmState` (`RealmServer::realmTextFor`, `ServerHost::realmText`, sent on change) → `ClientWorld::realmText` →
  `PortalDirector::readRemote` (`remote`, `remoteGates`; `gateInReach` uses them; main.cpp sends picks with `remote->gate`).
  Protocol VERSION 7.
- Seamless on a server: client `watches` (main.cpp: a `Watch` per far world: ClientWorld in watch mode + a "srv:" session from
  `Worlds::addRemote`; the lobby session is named "srv:<world>" too, `Worlds::get` finds it), far streamers keyed "srv:<world>",
  `PortalLink::viewOnly` links from RealmState `link` lines. Server: `Client::watching/watchAt`, `routeWatch`, `welcomeWatcher`,
  `demote`/`promote`/`watcherNamed`, `RealmServer::moved` swaps when the far host has a watcher of that name, else Travel.
  Snapshots with `you.id == 0` aren't reconciled (a connection mid-swap). The client crosses on its own prediction
  (`remoteTick` → `crossIntoWatched(world, t, false)`, `pendingCross`); the server's Swap confirms (on a watch connection)
  or leads (`crossIntoWatched(…, true)`). Watchers' Inputs are kept for `promote`.
- Chests: `Msg::Container` / `ContainerState`, `ServerHost::container` (item counts conserved, showcase refused, equips kept),
  main.cpp `remoteBox`/`remoteBoxOpen`/`remoteBoxSent`. Parries: `Simulation::pendingHits`/`landPending` (resolveHits `defer`).
  Ragdoll target: `BodyPoses::update` (Human&). Swing: `BodyState::F_SWING`/`swingT`, `Human::puppetSwing`. Protocol VERSION 11.

## Testing here (no screen)

- **Preferred: scripts.** `VOXELRPG_SCRIPT=<file>` with `world <name>` / `newworld <name> <seed>`, `pos`, `look`, `wait`,
  `walk`, `shot <file>`, `dbg` (draws, hidden sections, combat, gate in reach / menu), `cmd <console command>` (e.g.
  `cmd time 17`, `cmd mode survival`, `cmd portal open crypt`, `cmd dungeon tp portal`), `atportal dx dy dz`,
  `pad <buttons>` with `VOXELRPG_FAKE_PAD=<file>` (a pretend controller), `equip <item>`, `join <address> <name>`.
  For combat, set `VOXELRPG_FIXED_DT=0.0333` so presses land at the same game time each run. Run under
  `MESA_GL_VERSION_OVERRIDE=4.6 MESA_GLSL_VERSION_OVERRIDE=460 LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1280x720x24"`
  (about 1 fps). Keep `chunk_distance` low in the scratch copy's data/settings.toml for shots from high up.
- Driving the game by hand (tools/xin.py) is slower and flakier; notes below are for when a script can't do it.
- **Tests that fail on master now** (Claude, 2026-12-17, at ddabf14 on Eddie's Windows / MSVC build; 50 of 56 pass).
  All five failed the same way at 27afd81, so they're older than the header split, respawn and clothing commits:
  `blueprint_test` (the church, plain and in Chapel Stone), `hit_test` (`ms_strike5`: fastest outside its window,
  458 vox/s at 0.82 s), `impostor_test` (oak_0 changed: re-run `tree_impostors`), `smooth_test` (a bark vertex 1.64
  voxels from its log), `villager_test` ("who lives here" puts three homes all north-west). `sound_test` is flaky:
  it failed once in a full run and passed alone. Fix one, take it off this list.

## Building and running the game in a cloud session (Linux)

Some cloud images have no X11/GL development headers, no `xdotool` and no package
installs, but do have the runtime libraries (Mesa llvmpipe, libGL, libX*), Xvfb and
git access to public GitHub. What worked (2026-11-15):

1. Sources: `git clone --depth 1` glm (1.0.1), tomlplusplus (v3.4.0), glfw (3.4).
2. Missing headers: `tiawl/X11.zig` (branch `stable`) has `Xrandr.h Xinerama.h XInput.h
   XInput2.h Xfixes.h` and `Xcursor/Xcursor.h.in` (fill in the version macros);
   `mirror/mesa` (sparse: `include/GL include/KHR`) has the GL headers. Copy only the
   missing ones into one include folder, and make `libGL.so`, `libXrandr.so`, … symlinks
   to the installed `.so.N` files in a lib folder.
3. Configure: `cmake -S <repo> -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Release
   -DVOXELRPG_TESTS=ON -DFETCHCONTENT_SOURCE_DIR_{GLFW,GLM,TOMLPLUSPLUS}=<clones>
   -DCMAKE_INCLUDE_PATH=<inc> -DCMAKE_LIBRARY_PATH=<lib> -DCMAKE_{C,CXX}_FLAGS=-I<inc>
   -DOpenGL_GL_PREFERENCE=LEGACY -DOPENGL_gl_LIBRARY=<lib>/libGL.so -DOPENGL_INCLUDE_DIR=<inc>
   -DGLFW_BUILD_WAYLAND=OFF`. Build in a folder OUTSIDE the repo (the repo tracks `build/`).
4. Run from a scratch copy of `data/` and `shaders/` (the game writes saves and settings):
   `Xvfb :99 -screen 0 1280x720x24 &` then `DISPLAY=:99 LIBGL_ALWAYS_SOFTWARE=1
   MESA_GL_VERSION_OVERRIDE=4.6 MESA_GLSL_VERSION_OVERRIDE=460 ./VoxelRPG`
   (the game asks for GL 4.6; llvmpipe reports 4.5). Lower `chunk_distance` to 3 in the
   copy's settings.toml; screenshots with `import -window root shot.png`.
5. Input without xdotool: `tools/xin.py` (XTest through ctypes: click, key, down/up, type, rel).
   At software-render frame rates HOLD keys: backtick 1.2 s to open the console, Enter 1.0 s
   per command (shorter presses get missed and commands run together), Escape to close.
   F5 held 1 s toggles third person. Frames are clamped to 0.25 s of game time, so the
   game runs in slow motion here; timers take 2-4x longer in real time. Inside or near a
   dense canopy frames take seconds and input is lost: set up scenes by editing the
   scratch save's player.dat (pos, look=<yaw> <pitch>, mode, inv.selected, dev.slotN)
   instead of steering, and read logs.dat etc. for positions. `bdown`/`bup` hold the mouse.
6. Driving tips that worked on 2026-11-19 (1280x720, software GL, ~3-5 fps): open the console with
   `xin down grave; sleep 0.5; xin up grave` and screenshot to check it opened (a quick `key` press
   can toggle it twice); `type` then `key Return` works once it's open. In menus hold the left button
   0.7 s (`bdown 1; sleep 0.7; bup 1`) after `move`; the hammer's menu opens on a right TAP of
   0.25-0.3 s (longer starts taking a piece down). While playing, `move`/`rel` turn the view (the
   cursor is captured), so use several small `rel` steps. The world remembers the player mode:
   spectator's camera is separate from the body (console `tp` moves the body, not the camera), so
   use `mode dev` (Test Play) before `tp`. `blueprint place <name> [turns] [palette]` and
   `village [seed] [roads] [length] [palette]` build at the player (aim at the sky so the aimed
   block isn't used). A Flat world in Test Play is the quickest stage for building screenshots.

## Packaging and downloads (added with server phase 3)

- `build.bat` builds game + server + tests (Release); on Linux `./build.sh` (same, plus `check` to run every test,
  `package`, `clean`; Eddie's Zorin laptop is a Linux test machine since 2026-12-09). `package.bat` builds, then runs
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
