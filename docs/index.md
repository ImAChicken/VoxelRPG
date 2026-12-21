# VoxelRPG engine docs

How the VoxelRPG engine works, written to be read: what each system does, why
it's built the way it is, and where its code and data live. These pages sit in
the repo next to the code, so they change with it.

VoxelRPG is a C++17 / OpenGL 4.6 voxel engine and the game built on it. The
world is made of 4-inch voxels, generated from a seed, streamed in chunks, and
drawn with a painted, toon-like look. It runs single-player or on a server.

## Where to start

| If you want to... | Read |
|---|---|
| Build it, run it, run the tests | [Building and running](getting-started/building-and-running.md) |
| Get the big picture: folders, the frame, the rules the code follows | [Engine overview](engine/overview.md) |
| Know how a world is made from a seed | [World generation](world/world-generation.md) |
| Build or debug the Caribbean hub | [Village, lighting, water and persistence](world/caribbean.md) |
| Compare lamp settings or trace light leaks | [Baked lighting](rendering/baked-lighting.md) |
| Know how it's drawn | [Rendering overview](rendering/overview.md) |
| Add or change blocks, items, trees, biomes... | [Data and registries](data/registries.md) |
| Re-make generated pictures, run a test | [Tools and tests](tools/tools-and-tests.md) |

## The sections

- **Getting started**: [building and running](getting-started/building-and-running.md).
- **Engine**: [overview](engine/overview.md): the folders, the frame loop, units, and the rules every change follows; [combat](engine/combat.md): focus, growing weapons, mana, the martial staff, monster moves (gap closers, packs, rune casters).
- [Avatars: the character builder's base models](engine/avatars.md)
- [Death and respawning](engine/death-and-respawn.md): the 30 s revive window, the last bonfire (any world) or the last portal, the death menu, on a server too
- **World**: [world generation](world/world-generation.md), [dimensions, portals and dungeons](world/dungeons.md).
- **Rendering**: [overview](rendering/overview.md), [trees](rendering/trees.md),
  [grass and the painted ground](rendering/grass-and-ground.md),
  [level of detail: every distance in one place](rendering/lod.md).
- **Data**: [registries](data/registries.md): the `data/registry/*.toml` files the game is tuned from.
- **Tools**: [tools and tests](tools/tools-and-tests.md).
- **Project**: [working on these docs](project/working-on-the-docs.md), [handoff history](project/handoff-history.md).

## Other documents in the repo

These live at the repo root and are written for whoever is working on the code
right now, more than for reading:

- `AGENTS.md`: a dense map of the code for coding agents (and anyone who wants
  the short version): where things are, the owner's rules, conventions.
- `HANDOFF.md`: what's being worked on now and by whom.
- `ROADMAP.md`: what's ahead and the design direction.
- `CHANGELOG.md`: everything that's been built, newest first, with who asked
  for it and why. The best place to find out *why* something is the way it is.
- `BUILDING.txt`: the command list for building, packaging and sharing.

## Reading these pages

They're plain Markdown. Read them on GitHub, in an editor, in
[Obsidian](https://obsidian.md) (open `docs/` as a vault), or as a website:
`pip install zensical`, then `zensical serve` at the repo root and open
<http://localhost:8000>. See [working on these docs](project/working-on-the-docs.md).
