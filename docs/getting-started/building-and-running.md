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
| Zips for friends (`dist/`; before a release read BUILDING.txt "MAKE THE DOWNLOADS FOR FRIENDS") | `.\package.bat` | `./build.sh package` |
| Start clean | delete `build\` | `./build.sh clean` |

Underneath, that's:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVOXELRPG_TESTS=ON
cmake --build build -j8
```

**Adding a `.cpp` file or changing `CMakeLists.txt` means re-running CMake's
configure step** (the sources are a glob).

### How the code is split into files

A system is a header plus, for the big ones, a `.cpp` with its function bodies
(`ui/CharacterScreen.h` and `ui/CharacterScreen.cpp`). Small functions stay inline
in the header; that's where the hot ones are.

- **New code:** put the bodies of big functions in the header's `.cpp` (make one if
  there isn't one). Or write them in the header and run
  `python tools/outline_header.py src/<path>.h`: it moves every function body of 6
  lines or more out (declarations stay, with their comments), appending to the
  `.cpp`. It leaves templates, `constexpr`, `auto`-returning functions, operators
  and anything inside an `#if` where they are.
- **Which target a `.cpp` belongs to:** if its header's includes reach OpenGL
  (`glad`), GLFW or miniaudio, it's the game's: CMake finds it by itself. Otherwise
  add it to `CORE_SOURCES` in `CMakeLists.txt`, so the server and the tests link it
  (a test that calls a function only in a game `.cpp` won't link).
- **Why:** before 2026-12-16 the engine was nearly all headers, so `main.cpp`
  compiled all of it and `main.obj` reached about 140 MB. MSVC's linker failed on it
  (`LNK1430: invalid or corrupt COFF object`). With the bodies in their own files,
  `main.obj` is a fraction of that, and changing one screen recompiles that screen's
  `.cpp`, not the whole game.
- **A header must compile on its own** (each `.cpp` includes only its header): give it
  the includes it uses rather than relying on what main.cpp included before it.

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

On a fresh CMake build, enable `-DVOXELRPG_TESTS=ON` before counting test executables. On Windows, chest_test and farm_test write scratch saves under `/tmp` on the current drive. When testing a clean checkout on a temporary drive letter, create a writable `tmp` folder at that drive's root first. A missing folder can cause save/load assertions in both tests. Run suites serially to avoid sharing scratch files.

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
