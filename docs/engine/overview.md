# Engine overview

The big picture: how the engine is split up, what happens each frame, and the
rules every change follows. For "which file does X", `AGENTS.md` at the repo
root has the detailed map; this page explains the shape of it.

## Units and sizes

- **1 voxel = 4 inches.** 3 voxels is a foot; a person is 16-18 voxels tall.
- **A chunk** is 128 x 128 voxels across and 1024 tall, stored as 8 sections of
  128³ (runs of the same block, compressed). Sea level is 160.
- Distances in code and in these docs are in voxels unless they say otherwise.

## The layers

The engine is split so the game can run with or without a screen. A server is
the same game with no window; a test is the same game driven by a program.

```mermaid
flowchart TB
    subgraph Data["data/ (TOML, pictures, models)"]
        reg["registries: blocks, items, NPCs, trees, biomes..."]
    end
    subgraph Session["GameSession: one open world, no graphics"]
        gen["world generator (worldgen/, chunk/)"]
        chunks["voxels: ChunkManager"]
        editor["WorldEditor: every change to the world"]
        structs["structures, chests, felled trees"]
        sim["Simulation: every body, one fixed tick"]
    end
    subgraph Game["The game (main.cpp)"]
        input["input → intent"]
        render["renderers (render/, renderer/)"]
        ui["screens (ui/)"]
    end
    Data --> Session
    input --> sim
    Session --> render
    Session -. "the same session, over the wire" .-> Server["VoxelRPG-Server"]
```

- **GameSession** (`server/GameSession.h`) is one open world: its generator,
  voxels, physics, editor, structures, containers, and the Simulation. The
  headless server runs one; single player runs one too, so a world plays the
  same either way. Several can be open at once (portals and instances), so
  anything belonging to one world lives on its session, never in a global.
- **Simulation** (`sim/Simulation.h`) is the game without a screen: every body
  (players and NPCs), one fixed physics tick at a time (movement, ragdolls,
  brains, combat, death). It knows nothing about windows or drawing. A server
  runs it with each player's intent; a client runs the same code to predict
  its own player.
- **The game** (`main.cpp`) owns the window, loads the data, turns keys and
  pads into intent, steps the session, draws the world, then the screens.

## A frame

`main.cpp` is long; its sections are marked with `// ── Name ──` banners, so
`grep -n "// ── " src/main.cpp` lists them. Each frame, in order:

1. **Input**: keys, mouse and pad become a `HumanIntent` (`entity/PlayerController.h`).
2. **Step**: the Simulation runs its fixed ticks (on a server, the client sends
   the intent and reconciles with what comes back: `client/ClientWorld.h`).
3. **Stream**: chunks near the player are generated or loaded and meshed on
   worker threads (`world/WorldStreamer.h`, `chunk/ChunkManager.h`).
4. **Draw the world**: light and haze for the frame, shadows, the voxel chunks,
   the far terrain beyond them, water, characters, props, effects, portals.
   See [rendering](../rendering/overview.md).
5. **Screens**: the HUD and any open menu (`ui/`).
6. **Sound**: the listener at the camera (`audio/`).

## The rules every change follows

These come from the owner and are repeated in `AGENTS.md`:

- **Data over code.** Anything tunable (blocks, items, structures, costs,
  movesets, NPCs, loot, decorations, biomes) lives in `data/registry/*.toml`
  and reloads with **F6** in game. Prefer a new field there to a constant in
  C++. See [registries](../data/registries.md).
- **World edits go through `world/WorldEditor.h`** (batched, tagged with who
  made them, undoable for dev edits). Never write to chunks directly. Player
  actions go through `game/WorldActions.h` (`act()`), the one code path both
  single player and the server use, so they can't disagree.
- **Multi-block things are structure instances** (`world/StructureManager.h`):
  ordinary voxels plus a record of type, origin, rotation and state.
- **Modular tools.** Every terrain or building operation can be called from
  the player's tools, the dev tools and the console.
- **Every visual feature has a plain setting** that turns it back to the
  simple look, so it can be compared and turned off on a weak machine.
- **Every draw distance is in [the LOD table](../rendering/lod.md)**; change a
  distance, change its row.
- **Block and item ids are not the same on every machine.** Anything sent over
  the network goes through the name map (`proto::IdMap`).
- **Never include `<windows.h>` from a header**: its `near` / `far` macros
  break code after it. Windows calls live in their own `.cpp`.

## The folders (`src/`)

| Folder | What's in it |
|---|---|
| `main.cpp` | window, data loading, the frame loop |
| `game/` | gameplay rules with no graphics: items, inventory, building, combat, fishing, trading, settings, commands |
| `world/` | a world's state: editing, structures, chests, streaming, light, decorations, saves, portals |
| `worldgen/` | the world types (island, valley, vertical slice, starter, sky, dungeon, flat) |
| `chunk/` | chunk storage, the generator base class, tree shapes, chunk files |
| `sim/` | the Simulation and what it ticks (roaming spawns, the ATV) |
| `npc/` | NPC types, factions, brains, senses, pathfinding, fights |
| `entity/`, `physics/` | bodies, players, movement through voxels, ragdolls |
| `character/` | how people and monsters look and animate |
| `render/`, `renderer/` | meshing and every renderer; the OpenGL state and draw calls |
| `ui/` | every screen |
| `audio/` | the mixer, sound effects, voices, music |
| `server/`, `client/`, `net/` | the headless session, hosting, joining, the wire protocol |
| `voxel/` | the block registry |
| `dungeon/` | dungeon tiles and how runs are laid out |

Each system is a header (what it is: its classes, declarations and small inline functions) and, for the bigger
ones, a `.cpp` of the same name with the function bodies. Until 2026-12-16 nearly everything was header-only, so
main.cpp compiled the whole engine in one object file; that file outgrew what MSVC's linker reads (LNK1430), and
`tools/outline_header.py` moved the bodies of the 98 biggest headers out ([the build](../getting-started/building-and-running.md#how-the-code-is-split-into-files)).
`voxelrpg_core` (CMake) holds every `.cpp` that doesn't touch OpenGL, GLFW or the sound device: the server and the
tests link it. The rest (renderers, screens, sound) is in the game only.
Each file opens with a banner comment saying what the system is; big files are
split by `// ──` section banners.
