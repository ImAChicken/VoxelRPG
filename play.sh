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

# the repo root, even when started through a link (the game reads data/ from here)
cd "$(dirname "$(readlink -f "$0")")" || exit 1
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

# say so where someone can see it: a desktop notice / dialog if there's no terminal
tell() {
    echo "$1"
    if [ ! -t 1 ]; then
        if command -v zenity >/dev/null 2>&1; then zenity --error --title="VoxelRPG" --text="$1" 2>/dev/null
        elif command -v notify-send >/dev/null 2>&1; then notify-send "VoxelRPG" "$1"
        fi
    fi
}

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
