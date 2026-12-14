# Building and running

The short version. `BUILDING.txt` at the repo root is the full command list
(packaging zips for friends, switching computers, what to do when a build goes
wrong); keep the two in step.

## What you need

- **Windows:** Visual Studio (C++), CMake, git. Everything runs in PowerShell
  from the repo root (the folder with `CMakeLists.txt`).
- **Linux** (Ubuntu-based, e.g. Zorin): once,
  ```
  sudo apt install build-essential cmake git libgl-dev libx11-dev libxrandr-dev \
      libxinerama-dev libxcursor-dev libxi-dev libxkbcommon-dev libssl-dev
  ```
- A GPU with **OpenGL 4.6**.
- Internet for the first build: CMake downloads GLFW, GLM, toml++, ozz
  (animation) and ENet (networking).

## Build

| | Windows | Linux |
|---|---|---|
| Game + server | `.\build.bat` | `./build.sh` |
| Also every test | `.\build.bat tests` | `./build.sh tests` |
| Everything, then run every test | | `./build.sh check` |
| Zips for friends (`dist/`) | `.\package.bat` | `./build.sh package` |
| Start clean | delete `build\` | `./build.sh clean` |

Underneath, that's:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVOXELRPG_TESTS=ON
cmake --build build -j8
```

**Adding a `.cpp` file or changing `CMakeLists.txt` means re-running CMake's
configure step** (the sources are a glob). Most of the engine is header-only,
so this is rare.

## Run

Always from the repo root: the game loads `data/` and `shaders/` relative to it.

| | Windows | Linux |
|---|---|---|
| The game | `.\build\bin\Release\VoxelRPG.exe` | `build/bin/VoxelRPG` |
| A server | `.\build\bin\Release\VoxelRPG-Server.exe` | `build/bin/VoxelRPG-Server` |
| A fake second player | `net_bot.exe 127.0.0.1 bot1 600` | `build/bin/net_bot ...` |

The server makes a world called `server` in `saves/` if it's missing
(`VoxelRPG-Server showroom --dev` opens a dev world by name). In the game:
Join Server, leave the address empty for this computer.

### From Steam (Linux)

`play.sh` at the repo root launches the current build. Add it to Steam once as a
non-Steam game (Add a Game → Add a Non-Steam Game → Browse → `play.sh`; leave
Proton off), and Play runs whatever is in `build/`. It goes to the repo root
first (also through a link), puts back the system's libraries in place of the
Steam Runtime's (which can stop a locally built game opening), and builds first
if there's no build. In the shortcut's Launch Options:

| | |
|---|---|
| (nothing) | play the current build |
| `--build` | rebuild first (seconds when nothing changed) |
| `--update` | `git pull`, rebuild, then play |

A failed pull or build says so in a dialog and plays the last build; the details
are in `logs/launch.txt`. It works from a terminal too: `./play.sh --update`.

**Steam from Flathub** (Zorin's Software store) runs in a sandbox: Browse gives
it only a copy of `play.sh`, and there's no compiler or system library inside.
Once, from the repo folder:

```
flatpak override --user --filesystem="$PWD" \
    --talk-name=org.freedesktop.Flatpak com.valvesoftware.Steam
```

then restart Steam and set the shortcut's **Target** to the full path of
`play.sh` (quoted) and **Start In** to the repo folder. `play.sh` notices the
sandbox and starts itself outside it with `flatpak-spawn --host`. The second
permission lets Steam start anything outside its sandbox; Valve's own `.deb`
Steam needs none of this. Undo with
`flatpak override --user --reset com.valvesoftware.Steam`.

## Test

The tests are headless programs, one per system (`build/bin/*_test`). Run them
from the repo root; each ends with **`all passed`**. `./build.sh check` runs
them all. See [tools and tests](../tools/tools-and-tests.md) for what each covers.

## Where things are written

- `saves/`: worlds (not in git).
- `data/settings.toml`: the settings (the game rewrites it; it is in git with
  the owner's values).
- `logs/game.txt`: the last run's log; `crash-*.txt` after a crash. Pushed on
  purpose, so a bug report comes with its log.

## The hand-painted building textures

The hammer's detailed materials use Sunichawa's free texture pack, which can't
be re-shared as files, so it isn't in git. Once per computer, unzip
`SeamlessPack1.zip` into `data/textures/sunichawa/` (any layout: the game looks up
to 3 folders deep, so Windows' Extract All adding a folder is fine; BUILDING.txt has the
steps). Without it those blocks draw with plain tiles; everything else works.
