#!/usr/bin/env bash
# Launches the current Linux build. Made for Steam (Add a Game -> Add a Non-Steam
# Game -> Browse -> this file), but works from a terminal or a desktop shortcut too.
# See BUILDING.txt, LINUX -> STEAM.
#   ./play.sh            run build/bin/VoxelRPG (builds it first if it isn't there)
#   ./play.sh --build    rebuild first (fast when nothing changed), then run
#   ./play.sh --update   git pull, rebuild, then run
# In Steam, put --build or --update in the shortcut's Launch Options.
# Anything else on the line goes to the game. VOXELRPG_BUILD_DIR as in build.sh.
set -uo pipefail

HERE="$(dirname "$(readlink -f "$0")")"

# say so where someone can see it: a desktop notice / dialog if there's no terminal
tell() {
    echo "$1"
    if [ ! -t 1 ]; then
        if command -v zenity >/dev/null 2>&1; then zenity --error --title="VoxelRPG" --text="$1" 2>/dev/null
        elif command -v notify-send >/dev/null 2>&1; then notify-send "VoxelRPG" "$1"
        fi
    fi
}

# Steam from Flathub (Zorin's Software store) runs in a sandbox without the compiler
# or this system's libraries: start this script again outside it, on the computer
# itself. Needs Steam allowed to see the repo folder and to start programs outside
# its sandbox (BUILDING.txt, LINUX -> STEAM: the flatpak override line).
if [ -f "${VOXELRPG_FLATPAK_INFO:-/.flatpak-info}" ] && [ -z "${VOXELRPG_OUTSIDE:-}" ]; then   # (the file every Flatpak sandbox has)
    case "$HERE" in
    /run/flatpak/doc/*)
        tell "Steam was given a copy of play.sh, not the repo folder. Do the Flatpak steps in BUILDING.txt (LINUX -> STEAM), then in Steam: Properties -> Target: the full path to play.sh in the repo."
        exit 1 ;;
    esac
    # from the repo folder, whatever Steam's "Start In" is (flatpak-spawn starts outside
    # in the folder it was called from: an old Start In, like the copy's
    # /run/flatpak/doc/... folder, isn't there outside). Steam's overlay can't follow
    # the game outside anyway: its preload only makes flatpak-spawn print warnings
    cd "$HERE" || exit 1
    unset LD_PRELOAD
    # what happens here goes in logs/launch-sandbox.txt (Steam shows nothing of it)
    SLOG="$HERE/logs/launch-sandbox.txt"
    mkdir -p "$HERE/logs" 2>/dev/null
    spawn="$(command -v flatpak-spawn 2>/dev/null || true)"
    [ -z "$spawn" ] && [ -x /usr/bin/flatpak-spawn ] && spawn=/usr/bin/flatpak-spawn
    {
        echo "== $(date '+%Y-%m-%d %H:%M:%S')  play.sh $*  (inside Steam's Flatpak sandbox)"
        echo "flatpak-spawn: ${spawn:-not found}   PATH=$PATH"
        echo "DBUS_SESSION_BUS_ADDRESS=${DBUS_SESSION_BUS_ADDRESS:-unset}  DISPLAY=${DISPLAY:-unset}  WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-unset}"
    } > "$SLOG" 2>/dev/null
    why="flatpak-spawn isn't in Steam's sandbox"
    if [ -n "$spawn" ]; then
        if out="$("$spawn" --host --directory="$HERE" true 2>&1)"; then
            envs=()
            [ -n "${DISPLAY:-}" ] && envs+=("--env=DISPLAY=$DISPLAY")
            [ -n "${WAYLAND_DISPLAY:-}" ] && envs+=("--env=WAYLAND_DISPLAY=$WAYLAND_DISPLAY")
            echo "starting outside: $HERE/play.sh" >> "$SLOG" 2>/dev/null
            exec "$spawn" --host --directory="$HERE" --env=VOXELRPG_OUTSIDE=1 "${envs[@]}" "$HERE/play.sh" "$@"
        fi
        why="flatpak-spawn --host failed: ${out:-no message}"
    fi
    echo "$why" >> "$SLOG" 2>/dev/null
    tell "Couldn't start the game outside Steam's sandbox: $why. Details: $SLOG. If Steam lacks the permission: flatpak override --user --talk-name=org.freedesktop.Flatpak com.valvesoftware.Steam, then restart Steam (BUILDING.txt, LINUX -> STEAM)."
    exit 1
fi

# the repo root, even when started through a link (the game reads data/ from here)
cd "$HERE" || exit 1
B="${VOXELRPG_BUILD_DIR:-build}"
GAME="$B/bin/VoxelRPG"
mkdir -p logs
LOG="logs/launch.txt"

# Steam starts programs with its runtime's libraries first on the path; a game
# built against this system's libraries can fail to start with them. Put back
# what the system had (Steam keeps it in SYSTEM_LD_LIBRARY_PATH). LD_PRELOAD
# stays: that's the Steam overlay.
if [ -n "${SYSTEM_LD_LIBRARY_PATH+x}" ]; then
    export LD_LIBRARY_PATH="$SYSTEM_LD_LIBRARY_PATH"
elif [ -n "${STEAM_RUNTIME:-}" ]; then
    unset LD_LIBRARY_PATH
fi

build=0
update=0
args=()
for a in "$@"; do
    case "$a" in
    --build)  build=1 ;;
    --update) update=1; build=1 ;;
    *)        args+=("$a") ;;
    esac
done
[ -x "$GAME" ] || build=1

{
    echo "== $(date '+%Y-%m-%d %H:%M:%S')  play.sh $*"
    echo "commit: $(git log --oneline -1 2>/dev/null || echo '?')"
} > "$LOG"

if [ "$update" = 1 ]; then
    if ! git pull --ff-only >> "$LOG" 2>&1; then
        tell "git pull failed (local changes, or no network?). Playing the build that's there. Details: $PWD/$LOG"
    fi
fi

if [ "$build" = 1 ]; then
    if ! ./build.sh >> "$LOG" 2>&1; then
        if [ -x "$GAME" ]; then
            tell "The build failed; playing the last build instead. Details: $PWD/$LOG"
        else
            tell "The build failed and there's no build to play. Details: $PWD/$LOG"
            exit 1
        fi
    fi
fi

echo "running $GAME ${args[*]:-}" >> "$LOG"
exec "$GAME" "${args[@]}"
